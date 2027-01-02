"""Palette, workshop tiles and hand-pixelled equipment. Keep list order stable."""
from pathlib import Path
import math
import random
import re
from gen_assets import blank, save_block, save_item

SOURCE = Path(__file__).resolve().parents[1] / "src"
COLORS = re.findall(r'COLOR\((\w+),"[^"]+",(\w+)\)', (SOURCE / "colors.def").read_text())
TILES = """COPPER IRON STEEL GILT VOIDSTEEL MARBLE HAY HONEY SUNSET RUNE STRUCTURE CHEST LINKED BARREL
CRATE SAFE FURNACE BLAST SMOKER OVEN KILN GLASSWORKS LOOM MAP TARGET HIVE JUKE SPAWNER TRACE RELAY
COMPARE PISTON STICKY OBSERVER DISPENSE DROPPER LAMP NOTE SOLAR ECHO AND OR NOT XOR CLOCK TALLY
MEMORY GEAR BELT RAIL POWER_RAIL DETECT ACTIVE BLAST_CART LIFT FILTER SOIL
GRAVESTONE""".split()
ICONS = """PICK AXE SHOVEL HOE SWORD DAGGER SPEAR HAMMER HELM MAIL LEGS BOOTS SHEARS BOW SHIELD ROD
FLINT BUCKET WATER LAVA SCOPE COMPASS CLOCK MAP LEAD SADDLE BRUSH WAND BAG PACK BOOK COIN STEEL COKE
GAS POWDER BOTTLE HERB HONEY APPLE FRUIT BREAD STEW PIE ROAST FEAST FISH POTION SPLASH MIST DYE PAINT
ROCKET DISC RELIC FOSSIL ARROW_FIRE ARROW_FROST ARROW_VENOM ARROW_VOLT MEAT LEATHER BONE EGG HEART
MILK ESSENCE""".split()


def shade(rgb, amount=0, alpha=255):
    return tuple(max(0, min(255, v + amount)) for v in rgb) + (alpha,)


def textile(kind, color):
    image = blank(16, 16)
    rng = random.Random(color)
    rgb = tuple(bytes.fromhex(color))
    for y in range(16):
        for x in range(16):
            if kind == 'GLASS':
                rim = min(x, y, 15-x, 15-y) == 0
                image[y][x] = shade(rgb, 60 if (x+y)%11 == 3 else 0, 218 if rim else 108)
            else:
                value = rng.randrange(-18, 19) if kind == 'WOOL' else rng.randrange(-5, 6)
                if kind == 'CLAY':
                    value += -29 + 10*((y//3)%2)
                image[y][x] = shade(rgb, value)
    return image


def machine(name):
    metal = dict(COPPER='c4744d', IRON='bfc6ce', STEEL='748692', GILT='f6b934',
                 VOIDSTEEL='523960', MARBLE='e3e1da', HAY='d9b046', HONEY='e58c19',
                 GRAVESTONE='8d9099',
                 STRUCTURE='603871', RUNE='403151', LINKED='215456', SOIL='78412e',
                 BLAST_CART='be4232', LAMP='c08b4e', SOLAR='386698')
    wood = name in 'CHEST BARREL CRATE SMOKER LOOM HIVE JUKE NOTE PISTON STICKY'.split()
    color = tuple(bytes.fromhex(metal.get(name, 'aa6636' if wood else '57616c')))
    image = blank(16, 16)
    rng = random.Random(name)
    for y in range(16):
        for x in range(16):
            edge = min(x, y, 15-x, 15-y)
            v = rng.randrange(-9, 10)
            if name in ('HAY','HIVE','SOIL') or wood:
                v -= 37 if y%4 == 0 else 0
            if name != 'SOIL':
                v += -48 if not edge else 28 if edge == 1 else 0
            if name in ('SUNSET','MAP'):
                v = 50 if y < 9 + math.sin(x)*2 else -41
            image[y][x] = shade(color, v)

    def rect(x0, y0, x1, y1, code):
        for y in range(y0, y1+1):
            for x in range(x0, x1+1):
                image[y][x] = shade(bytes.fromhex(code))
    dark, cream, red, aqua = '291e27','ffe5ae','ea5435','6ef6dc'
    if name == 'GRAVESTONE':
        # rounded slab, engraved cross, a little turf at the foot
        for x in range(16):
            image[15][x] = shade(bytes.fromhex('4c7a3a'), -6 if x % 3 else 12)
        rect(7,2,8,9,dark)
        rect(5,4,10,5,dark)
        rect(3,11,12,12,dark)
    elif name in ('CHEST','LINKED','SAFE','BARREL','HIVE'):
        rect(0,5,15,6,dark)
        rect(6,5,9,9,'e69f36' if wood else aqua)
        rect(7,7,8,8,dark)
    elif name in ('FURNACE','BLAST','SMOKER','OVEN','KILN','DISPENSE','DROPPER','OBSERVER','FILTER'):
        rect(3,3,12,5,dark)
        rect(3,8,12,12,dark)
        rect(5,10,10,11,red if name in ('FURNACE','OVEN','SMOKER') else aqua)
        if name == 'BLAST':
            for x in range(4,13,3):
                rect(x,7,x,13,'aca99b')
    elif name in ('RAIL','POWER_RAIL','DETECT','ACTIVE'):
        for y in (2,7,12):
            rect(0,y,15,y+1,'b6764a')
        for x in (2,12):
            rect(x,0,x+1,15,cream if name=='RAIL' else red)
        if name in ('DETECT','ACTIVE'):
            rect(6,5,9,10,aqua if name=='DETECT' else cream)
    elif name in ('PISTON','STICKY'):
        rect(0,0,15,4,'84bd42' if name=='STICKY' else 'efc486')
        rect(5,5,10,14,'969cad')
    elif name in ('TARGET','GEAR','LAMP','CLOCK','STRUCTURE','RUNE','SUNSET'):
        for y in range(16):
            for x in range(16):
                d = math.hypot(x-7.5,y-7.5)
                if name == 'SUNSET':
                    if y<8: image[y][x]=shade((247,116,76),7*y)
                    if d<3: image[y][x]=shade((255,235,140))
                elif d<7:
                    palette=[cream,red] if name=='TARGET' else [dark,'ffb04e' if name=='LAMP' else aqua]
                    rect(x,y,x,y,palette[int(d/2)%2])
    elif name in ('HAY','CRATE','LOOM','NOTE','JUKE','SPAWNER','BLAST_CART'):
        for i in range(2,15,4): rect(i,2,i,13,dark)
    elif name in TILES[28:] or name=='LIFT':
        rect(7,1,8,14,red)
        for i in range(5): rect(3+i,7-i,12-i,7-i,cream)
        for i in range(4):
            if (TILES.index(name)+1) >> i & 1: rect(2+3*i,11,3+3*i,12,aqua)
    return image


def icon(kind):
    image = blank(16,16)
    def line(x,y,u,v,col):
        n = max(abs(x-u),abs(y-v),1)
        for i in range(n+1):
            image[round(y+(v-y)*i/n)][round(x+(u-x)*i/n)]=shade(bytes.fromhex(col))
    silver, wood, amber, blue = 'f7f6e5','c48146','ffc553','6dd5ed'
    if kind in ICONS[:8] + ['BRUSH','WAND','ROD','SCOPE','BOW','SHEARS']:
        line(2,13,12,3,wood)
        line(2,14,12,4,'8b5636')
        if kind in ('SWORD','DAGGER','SPEAR','SCOPE','WAND'):
            start=9 if kind in ('DAGGER','SPEAR') else 5
            line(start,15-start,13,2,silver)
            line(start,16-start,13,3,blue)
            if kind in ('SWORD','DAGGER'): line(3,8,7,12,amber)
        elif kind in ('ROD','BOW','SHEARS'):
            line(2,13,4,4,silver)
            line(4,4,12,3,amber)
        else:
            width={'HOE':4,'SHOVEL':3,'AXE':5,'BRUSH':4}.get(kind,8)
            for i in range(width):
                x,y=6+i,2+i
                line(x,y,x+2,y,silver)
                line(x,y+1,x+1,y+1,blue)
                if kind in ('AXE','HAMMER','SHOVEL','BRUSH'): line(x,y,x,y+3,silver)
    else:
        colors=['b9cddd','ffba42','85bb50','df5049','9f75da','36bcd6']
        base=colors[ICONS.index(kind)%len(colors)]
        round_icon=kind in ('CLOCK','COMPASS','COIN','DISC','RELIC','FOSSIL','APPLE','FRUIT','ESSENCE')
        bottle=kind in ('POTION','MIST','SPLASH','BOTTLE','GAS','HONEY','MILK')
        for y in range(3,14):
            for x in range(3,13):
                if round_icon and math.hypot(x-7.5,y-8)>5.3: continue
                if bottle and y<7 and abs(x-7.5)>1: continue
                if kind in ('LEGS','BOOTS') and y>6 and x in (7,8):continue
                if kind=='HELM' and y>7 and 4<x<11:continue
                if kind=='SHIELD' and abs(x-7.5)>15-y:continue
                if kind in ('BUCKET','LAVA','WATER','PAINT'):
                    base='b3c2ca' if y>6 else dict(LAVA='fa6324',WATER='318acf').get(kind,'485061')
                if kind=='MILK':
                    base='f4f7f2' if y>7 else 'cdd6de'
                if kind=='ESSENCE':
                    base='bfefff' if math.hypot(x-7.5,y-8)<2.4 else '3f7f9f' 
                rgb=bytes.fromhex(base)
                image[y][x]=shade(rgb,40 if x<5 else -44 if x>10 or y>11 else 0)
        if bottle:line(6,2,9,2,wood)
        if round_icon:line(7,6,8,9,silver)
        if kind in ('PACK','BAG','BOOK','SADDLE'):line(3,7,12,7,wood)
        line(5,5,6,5,silver)
    for y,row in enumerate(image):
        for x,c in enumerate(row):
            if not c[3] and any(image[j][i][3] and image[j][i][0]!=32 for j in range(max(y-1,0),min(16,y+2)) for i in range(max(x-1,0),min(16,x+2))):
                row[x]=(32,27,42,255)
    return image


# Each harvest has its own silhouette and colour in the field and the bag.
HARVEST = {
    "GRAIN": ("e7b848", "grain"), "CARROT": ("f48625", "root"),
    "POTATO": ("c69655", "tuber"), "BEET": ("b72851", "root"),
    "CORN": ("ffd04c", "ear"), "RICE": ("ece5c5", "grain"),
    "PUMPKIN": ("e67b1c", "round"), "MELON": ("83bc49", "round"),
    "BERRIES": ("cb314b", "cluster"), "GRAPES": ("8454aa", "cluster"),
    "TOMATO": ("ee4127", "round"), "COCOA": ("9a532b", "ear"),
    "TEA": ("6db444", "leaf"), "COFFEE": ("7b422d", "cluster"),
}


def crop(name, field):
    hex_color, shape = HARVEST[name]
    color = tuple(bytes.fromhex(hex_color))
    plant = blank(16, 16)

    def dot(x, y, rgb, tone):
        if 0 <= x < 16 and 0 <= y < 16:
            plant[y][x] = shade(rgb, tone)

    def fruit(cx, cy, rx, ry):
        for y in range(-ry, ry+1):
            for x in range(-rx, rx+1):
                if (x/(rx+.25))**2 + (y/(ry+.25))**2 > 1:
                    continue
                rib = 28 if name in ("PUMPKIN", "MELON", "CORN") and x%3 == 1 else 0
                dot(cx+x, cy+y, color, -6*x-5*y-rib)

    green = (78, 140, 51)
    for x in ([3, 8, 12] if field or shape == "grain" else [8]):
        top = (x%3)+2 if field else 1
        for y in range(top, 16 if field or shape == "grain" else 7):
            dot(x, y, green, -2*y)
            if (y-top)%4 == 1:
                for i in range(1, 4):
                    for direction in [-1, 1]:
                        dot(x+i*direction, y+1-i, green, 7*i)
                        dot(x+i*direction, y+2-i, green, -12)
        if shape == "grain":
            for y in range(top, top+6):
                dot(x, y, color, -12)
                dot(x+(-1 if y%2 else 1), y-1, color, 18)

    if shape != "grain":
        if field:
            for x, y in [(4, 8), (9, 4), (12, 10)]:
                fruit(x, y, 2, 3 if shape in ("ear", "root") else 2)
        elif shape == "cluster":
            for x, y in [(5, 6), (11, 6), (8, 8), (5, 10), (10, 11), (7, 13)]:
                fruit(x, y, 2, 2)
        elif shape == "root":
            for y in range(5, 15):
                width = (15-y)//3 if name == "CARROT" else min(5, 15-y)
                for x in range(-width, width+1):
                    dot(8+x, y, color, -8*x-6*(y%3))
        elif shape == "leaf":
            fruit(4, 8, 3, 4)
            fruit(11, 7, 3, 5)
            fruit(8, 11, 2, 3)
        else:
            fruit(8, 9, 4 if shape == "ear" else 6, 4 if shape == "tuber" else 5)
    return plant


def generate():
    blocks = {name: machine(name) for name in TILES}
    for name,color in COLORS:
        for kind in ('WOOL','CONCRETE','GLASS','CLAY'):
            blocks[kind+'_'+name]=textile(kind,color)
    items = {name: icon(name) for name in ICONS}
    for name in HARVEST:
        blocks['CROP_'+name] = crop(name, True)
        items['CROP_'+name] = crop(name, False)
    assert len(blocks)+104 <= 256 and len(items)+12 <= 100
    for kind, entries, save in [('tile', blocks, save_block),('icon', items, save_item)]:
        with (SOURCE / ('workshop_'+kind+'s.def')).open('w') as f:
            for name in entries:
                file='work_'+name.lower()
                save(file,entries[name])
                f.write(f'ART({name},{file})\n')


if __name__ == '__main__':
    generate()
