"""Convert the supplied Bart FBX and Bullet Bike COLLADA pack using Blender.

Run with Blender --background --factory-startup --python this-file --
--bart path/to/model.fbx --bike path/to/BulletBike.zip --output path/to/sources.
Prepare Subaru in the same sources folder with prepare_subaru.py first.
"""
from pathlib import Path
import argparse
import math
import sys
import zipfile
import xml.etree.ElementTree as ET
import bpy
from mathutils import Matrix, Vector


def clear_scene():
    bpy.ops.object.select_all(action='SELECT')
    bpy.ops.object.delete(use_global=False)


def export(path,colors=False):
    bpy.context.view_layer.update()
    bpy.ops.export_scene.gltf(filepath=str(path),export_format='GLB',export_animations=False,
                              export_skins=True,export_yup=True,export_cameras=False,export_lights=False,
                              export_vertex_color='ACTIVE' if colors else 'MATERIAL')


def bart(source,output):
    clear_scene()
    bpy.ops.import_scene.fbx(filepath=str(source),use_anim=False)
    for material in bpy.data.materials:
        if not material.use_nodes:continue
        for node in material.node_tree.nodes:
            if node.type=='BSDF_PRINCIPLED':
                node.inputs['Metallic'].default_value=0
                node.inputs['Roughness'].default_value=.85
            if node.type=='TEX_IMAGE' and node.image:
                image=source.parent/Path(node.image.filepath.replace('\\','/')).name
                if not image.is_file():raise FileNotFoundError(image)
                node.image.filepath=str(image)
                node.interpolation='Closest'
                node.image.pack()
    rig=next(o for o in bpy.context.scene.objects if o.type=='ARMATURE')
    head=rig.matrix_world@rig.data.bones['m_neck2'].head_local
    eye=rig.matrix_world@rig.data.bones['l_eye'].head_local
    # glTF +Z front corresponds to Blender -Y. Rotate the complete hierarchy.
    if (eye-head).y>0:
        rotation=Matrix.Rotation(math.pi,4,'Z')
        for obj in bpy.context.scene.objects:
            if obj.parent is None:obj.matrix_world=rotation@obj.matrix_world
    export(output/'Bart.glb')


def bike(source,output):
    clear_scene()
    target=output/'BulletBike-source'
    target.mkdir(exist_ok=True)
    with zipfile.ZipFile(source) as archive:
        for name in archive.namelist():
            path=(target/name).resolve()
            if not path.is_relative_to(target.resolve()):raise ValueError(name)
            if name.endswith('/'):continue
            path.parent.mkdir(parents=True,exist_ok=True)
            path.write_bytes(archive.read(name))
    path=target/'Bullet Bike/menu.dae'
    doc=ET.parse(path)
    ns={'c':doc.getroot().tag.split('}')[0][1:]}
    images={e.get('id'):path.parent/e.findtext('c:init_from',namespaces=ns) for e in doc.findall('.//c:library_images/c:image',ns)}
    effects={}
    for effect in doc.findall('.//c:library_effects/c:effect',ns):
        parameters={e.get('sid'):e for e in effect.findall('.//c:newparam',ns)}
        texture=effect.find('.//c:diffuse/c:texture',ns)
        if texture is None:
            material=bpy.data.materials.new(effect.get('id'));material.use_nodes=True
            bsdf=material.node_tree.nodes.get('Principled BSDF')
            value=effect.findtext('.//c:diffuse/c:color',namespaces=ns)
            if value:bsdf.inputs['Base Color'].default_value=tuple(map(float,value.split()))
            bsdf.inputs['Metallic'].default_value=0;bsdf.inputs['Roughness'].default_value=.7
            effects[effect.get('id')]=material
            continue
        sampler=parameters[texture.get('texture')]
        surface=parameters[sampler.findtext('c:sampler2D/c:source',namespaces=ns)]
        image_id=surface.findtext('c:surface/c:init_from',namespaces=ns)
        material=bpy.data.materials.new(effect.get('id'))
        material.use_nodes=True
        bsdf=material.node_tree.nodes.get('Principled BSDF')
        tex=material.node_tree.nodes.new('ShaderNodeTexImage')
        tex.image=bpy.data.images.load(str(images[image_id]),check_existing=True)
        tex.image.pack()
        material.node_tree.links.new(tex.outputs['Color'],bsdf.inputs['Base Color'])
        color=material.node_tree.nodes.new('ShaderNodeVertexColor');color.layer_name='Color'
        mix=material.node_tree.nodes.new('ShaderNodeMixRGB');mix.blend_type='MULTIPLY';mix.inputs[0].default_value=1
        material.node_tree.links.new(tex.outputs['Color'],mix.inputs[1])
        material.node_tree.links.new(color.outputs['Color'],mix.inputs[2])
        material.node_tree.links.new(mix.outputs[0],bsdf.inputs['Base Color'])
        bsdf.inputs['Metallic'].default_value=0;bsdf.inputs['Roughness'].default_value=.7
        effects[effect.get('id')]=material
    materials={m.get('id'):effects[m.find('c:instance_effect',ns).get('url').lstrip('#')]
               for m in doc.findall('.//c:library_materials/c:material',ns)}
    sources={}
    for item in doc.findall('.//c:geometry/c:mesh/c:source',ns):
        accessor=item.find('c:technique_common/c:accessor',ns)
        stride=int(accessor.get('stride','1'))
        values=list(map(float,item.findtext('c:float_array',namespaces=ns).split()))
        sources[item.get('id')]=[values[i:i+stride] for i in range(0,len(values),stride)]
    positions={v.get('id'):v.find('c:input',ns).get('source').lstrip('#') for v in doc.findall('.//c:geometry/c:mesh/c:vertices',ns)}
    geometries={g.get('id'):g for g in doc.findall('.//c:geometry',ns)}
    controllers={c.get('id'):c.find('c:skin',ns).get('source').lstrip('#') for c in doc.findall('.//c:controller',ns)}
    up=doc.findtext('.//c:asset/c:up_axis',namespaces=ns)
    scale=float(doc.find('.//c:asset/c:unit',ns).get('meter','1'))
    axis=Matrix.Identity(4) if up=='Z_UP' else Matrix.Rotation(math.pi/2,4,'X')
    def visit(node,parent):
        local=Matrix.Identity(4)
        for child in node:
            kind=child.tag.split('}')[-1]
            if kind=='matrix':
                values=list(map(float,child.text.split()))
                local=local@Matrix([values[i:i+4] for i in range(0,16,4)])
            elif kind=='translate':local=local@Matrix.Translation(Vector(map(float,child.text.split())))
            elif kind=='rotate':
                x,y,z,degrees=map(float,child.text.split())
                local=local@Matrix.Rotation(math.radians(degrees),4,Vector((x,y,z)))
            elif kind=='scale':
                x,y,z=map(float,child.text.split());local=local@Matrix.Diagonal((x,y,z,1))
        world=parent@local
        for instance in list(node.findall('c:instance_geometry',ns))+list(node.findall('c:instance_controller',ns)):
            key=instance.get('url').lstrip('#')
            geometry=geometries[controllers.get(key,key)]
            bindings={b.get('symbol'):materials[b.get('target').lstrip('#')] for b in instance.findall('.//c:instance_material',ns)}
            for part in geometry.findall('c:mesh/c:triangles',ns):
                inputs=[(i.get('semantic'),i.get('source').lstrip('#'),int(i.get('offset'))) for i in part.findall('c:input',ns)]
                stride=max(i[2] for i in inputs)+1
                indices=list(map(int,part.findtext('c:p',namespaces=ns).split()))
                vertices=[];uv=[];colors=[]
                for i in range(0,len(indices),stride):
                    attrs={kind:sources[positions.get(src,src)][indices[i+offset]] for kind,src,offset in inputs}
                    vertices.append(attrs['VERTEX'][:3]);uv.append(attrs.get('TEXCOORD',[0,0])[:2]);colors.append(attrs.get('COLOR',[1,1,1,1]))
                mesh=bpy.data.meshes.new(node.get('name',key))
                mesh.from_pydata(vertices,[],[tuple(range(i,i+3)) for i in range(0,len(vertices),3)])
                mesh.update()
                layer=mesh.uv_layers.new(name='UVMap')
                color=mesh.color_attributes.new(name='Color',type='FLOAT_COLOR',domain='CORNER')
                for loop in mesh.loops:
                    layer.data[loop.index].uv=uv[loop.vertex_index]
                    value=colors[loop.vertex_index]
                    color.data[loop.index].color=tuple(value[:3])+(value[3] if len(value)>3 else 1.,)
                obj=bpy.data.objects.new(node.get('name',key),mesh)
                bpy.context.collection.objects.link(obj)
                obj.matrix_world=Matrix.Scale(scale,4)@axis@world
                material=bindings[part.get('material')]
                mesh.materials.append(material)
                for polygon in mesh.polygons:polygon.use_smooth=True
        for child in node.findall('c:node',ns):visit(child,world)
    for node in doc.findall('.//c:visual_scene/c:node',ns):visit(node,Matrix.Identity(4))
    # Bake source vertex colors into the glTF COLOR_0 attribute. The game's
    # material already multiplies that attribute with the retained albedo.
    for material in effects.values():
        nodes=material.node_tree.nodes
        image=next((n for n in nodes if n.type=='TEX_IMAGE'),None)
        if image is None:continue
        material.node_tree.links.new(image.outputs['Color'],nodes.get('Principled BSDF').inputs['Base Color'])
    export(output/'BulletBike.glb',colors=True)


if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('--bart',type=Path)
    parser.add_argument('--bike',type=Path)
    parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args(sys.argv[sys.argv.index('--')+1:])
    args.output.mkdir(parents=True,exist_ok=True)
    if args.bart:bart(args.bart,args.output)
    if args.bike:bike(args.bike,args.output)
