"""Convert ExtendedHUD travel bearings into OpenSpeedcam camera azimuths."""
import argparse
from pathlib import Path
from datetime import date

def convert(src,dst):
    rows=[]
    stamp='-'
    for line in src.read_text('utf-8-sig').splitlines():
        if line.startswith('# date '):
            stamp=date.fromisoformat(line.split()[-1]).strftime('%d-%m-%Y')
        if not line.strip() or line.lstrip().startswith('#'):
            continue
        lat,lon,limit,heading=line.split()
        limit,heading=int(limit),int(heading)
        if not (-90<=float(lat)<=90 and -180<=float(lon)<=180 and 0<=limit<=250 and -1<=heading<360):
            raise ValueError(line)
        mode,angle=(0,0) if heading<0 else (1,(heading+180)%360)
        rows.append(f'{len(rows)+1},{lon},{lat},1,{limit},{mode},{angle}')
    if not rows: raise ValueError('Empty database')
    header='IDX,X,Y,TYPE,SPEED,DIRTYPE,DIRECTION // OpenSpeedcam '+stamp
    dst.write_bytes(('\n'.join([header,'# Derived from ExtendedHUD, (c) OpenStreetMap contributors, ODbL 1.0',*rows])+'\n').encode())
    print(len(rows),dst)

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('source',type=Path)
    p.add_argument('output',type=Path)
    args=p.parse_args()
    convert(args.source,args.output)
