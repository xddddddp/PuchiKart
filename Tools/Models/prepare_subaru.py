"""Repair the supplied Subaru GLB's rotated inverse-bind matrices.

The source's geometry and skeleton stand along glTF +Y, but its bind matrices
rotate the skinned mesh onto -Z. Rebind to the supplied rest skeleton, leaving
the original vertices, textures, joint hierarchy and weights unchanged.
"""
from pathlib import Path
import argparse
import json
import os
import struct
import numpy as np
from scene import ASSETS, Scene


def prepare(source,output):
    os.environ['PK_MODEL_SOURCE']=str(source.parent)
    ASSETS['Subaru']=source.stem
    scene=Scene('Subaru')
    raw=bytearray(source.read_bytes())
    binary=28+struct.unpack_from('<I',raw,12)[0]
    done=set()
    for node_id,node in enumerate(scene.nodes):
        if 'skin' not in node or node['skin'] in done:continue
        done.add(node['skin'])
        skin=scene.doc['skins'][node['skin']]
        accessor=scene.doc['accessors'][skin['inverseBindMatrices']]
        view=scene.doc['bufferViews'][accessor['bufferView']]
        assert accessor['componentType']==5126 and accessor['type']=='MAT4'
        assert view.get('byteStride',64)==64
        matrices=np.array([np.linalg.inv(scene.world[joint])@scene.world[node_id] for joint in skin['joints']])
        data=matrices.transpose(0,2,1).astype('<f4').tobytes()
        start=binary+view.get('byteOffset',0)+accessor.get('byteOffset',0)
        raw[start:start+len(data)]=data
    # The blue COLOR_0 channels are auxiliary shading data from the source.
    # Keep the supplied skin/clothing albedos without multiplying that tint.
    for mesh in scene.doc['meshes']:
        for primitive in mesh['primitives']:primitive['attributes'].pop('COLOR_0',None)
    metadata=json.dumps(scene.doc,separators=(',',':')).encode('utf-8')
    metadata+=b' '*((-len(metadata))%4)
    payload=raw[binary:]
    length=12+8+len(metadata)+8+len(payload)
    result=struct.pack('<4sII',b'glTF',2,length)+struct.pack('<I4s',len(metadata),b'JSON')+metadata
    result+=struct.pack('<I4s',len(payload),b'BIN\0')+payload
    output.parent.mkdir(parents=True,exist_ok=True)
    output.write_bytes(result)
    print(f'Subaru inverse-bind matrices repaired in {len(done)} skins')


if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('source',type=Path)
    parser.add_argument('output',type=Path)
    args=parser.parse_args()
    prepare(args.source,args.output)
