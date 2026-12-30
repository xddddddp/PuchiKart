"""Assemble technical contact sheets from the actual PKM, PKR and PKD data."""
from pathlib import Path
from PIL import Image,ImageFont,ImageDraw
from icons import ICONS,decode,render,OUTPUT
from dance import dance_pose
from gesture import pose_parts
from scene import VEHICLES

NAMES={'Bart':'Bart Simpson','BulletBike':'Bullet Bike','Chaves':'Chavo','DonRamon':'Don Ramón','Nono':'Ñoño','Diego':'pinneaplito',
       'HotRod':'Hot Rod','WildWing':'Wild Wing','SpeedStar':'Speed Star',
       'Burger':'BK','Coin':'3 pesos','Gorra':'Gorra de Ramón','Quico':'Gorro de Quico',
       'Jon':'Jon Speed','MotoNew':'Vórtice','Barriga':'Edgar Vivar','Fasu':'Fasu Sanches',
       'Pill':'Viagra','Torta':'Torta de Hígado','Emanem':'emanem',
       'Pizza':'Torta de jamón','Sahur':'Tung Tung Tung Sahur','Pina':'Piña','Box':'Barril de objetos','Explosion':'Explosión'}
ORDER='Chaves Chilindrina DonRamon Jirafales Florinda Barriga Jaimito Nono Diego Asuka Alex Burro Mauricio Fasu Puchi Jenny Nermal Harry Tori Emanem Sahur Subaru Bart'.split()
DIR=Path(__file__).parent
GOLD='#F9BF61';WHITE='#EEF4F9';BLUE='#8CC7D3';LOW='#A1AEBE'

def text(draw,x,y,label,size,color=WHITE,bold=False,anchor='lt'):
    try:font=ImageFont.truetype('arialbd.ttf' if bold else 'arial.ttf',size)
    except OSError:font=ImageFont.load_default(size)
    draw.text((x,y),label,font=font,fill=color,anchor=anchor)

def panel(w,h,title,caption):
    img=Image.new('RGB',(w,h),'#0D151E')
    draw=ImageDraw.Draw(img)
    text(draw,27,22,'PUCHI KART',18,GOLD,True)
    text(draw,27,52,title,31,WHITE,True)
    text(draw,w-28,61,caption,17,BLUE,False,'rt')
    return img,draw

def tile(draw,x,y,w,h):
    draw.rounded_rectangle((x+2,y+2,x+w-3,y+h-3),radius=8,fill='#192633')
    draw.line((x+14,y+h-37,x+w-14,y+h-37),fill='#31414F')

def icons():
    objects=[k for k in ICONS if k not in VEHICLES and k not in ORDER]
    items=[*VEHICLES,*ORDER,*objects]
    assert len(items)==len(set(items))==len(ICONS)
    w,h=202,217
    rows=(len(items)+5)//6
    page,d=panel(w*6+40,110+rows*h+215,'Iconos y geometría de pista',
                 f'{len(ORDER)} pilotos    /    {len(VEHICLES)} vehículos    /    {len(objects)} objetos')
    for j,key in enumerate(items):
        x=20+j%6*w;y=99+j//6*h
        tile(d,x,y,w,h)
        icon=Image.open(OUTPUT/'Icons'/(key+'.png')).convert('RGBA')
        icon.thumbnail((168,168),Image.Resampling.LANCZOS)
        page.paste(icon,(x+(w-icon.width)//2,y+7),icon)
        text(d,x+w//2,y+h-28,NAMES.get(key,key),17,WHITE,True,'mt')
    y=99+rows*h
    for k,(nm,yaw) in enumerate([('Start',0),('Start',180),('Explosion',23)]):
        x=20+2*k*w
        tile(d,x,y,2*w,h)
        size=2*w-12 if k<2 else 166
        image=render(decode(nm),yaw,2,size=size,aa=2)
        image=image.crop((0,max(0,size//2-82),size,min(size,size//2+82)))
        page.paste(image,(x+w-size//2,y+8),image)
        text(d,x+w,y+h-28,['Meta · anverso','Meta · reverso','Explosión de la piña'][k],17,WHITE,True,'mt')
    page.save(DIR/'Referencia-iconos.png')

def rig():
    w,h=452,229
    page,d=panel(w*3+40,((len(ORDER)+2)//3)*h+119,'Poses de los pilotos','Brazo de acierto    /    Baile    /    Reacción al choque')
    for j,nm in enumerate(ORDER):
        x=20+j%3*w;y=99+j//3*h
        tile(d,x,y,w,h)
        pieces=decode(nm)
        poses=[pose_parts(nm,pieces,.81,0),dance_pose(nm,pieces,.19),dance_pose(nm,pieces,.19,.25)]
        for k,mesh in enumerate(poses):
            img=render(mesh,20 if k!=1 else 6,6,size=146,aa=2)
            page.paste(img,(x+6+k*147,y+22),img)
        text(d,x+16,y+h-27,f'{j+1:02}',16,GOLD,True)
        text(d,x+52,y+h-27,NAMES.get(nm,nm),17,WHITE,True)
    page.save(DIR/'Referencia-poses.jpg',quality=93,subsampling=0)

if __name__=='__main__':
    icons()
    rig()
