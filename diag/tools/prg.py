import sys,struct
def load(p):
    d=open(p,'rb').read()
    dx=bytes(b^0xF7 for b in d)
    return d,dx
def tables(p):
    d,dx=load(p)
    off=struct.unpack_from('<i',d,0x84)[0]
    out={}
    if off<=0 or off>=len(d): return out
    n=struct.unpack_from('<i',dx,off)[0]
    for i in range(n):
        b=off+4+i*0x50
        name=dx[b:b+0x40].split(b'\0')[0].decode('cp1252')
        col,_,cols,rows=struct.unpack_from('<iiii',dx,b+0x40)
        q=col; t=[]
        for r in range(rows+1):
            row=[]
            for c in range(cols):
                e=dx.index(b'\0',q); row.append(dx[q:e].decode('cp1252')); q=e+1
            t.append(row)
        out[name]=t
    return out
def jobs(p):
    d,dx=load(p)
    off=struct.unpack_from('<i',d,0x88)[0]
    n=struct.unpack_from('<i',d,off)[0]
    r=[]
    for i in range(n):
        b=off+4+i*0x44
        r.append(dx[b:b+0x40].split(b'\0')[0].decode('cp1252'))
    return r
def info(p):
    d,dx=load(p)
    off=struct.unpack_from('<i',d,0x90)[0]
    if off<=0: return ''
    n=struct.unpack_from('<i',d,off)[0]
    return dx[off+4:off+4+n].decode('cp1252','replace')
if __name__=='__main__':
    p=sys.argv[1]
    if len(sys.argv)>2:
        for r in tables(p).get(sys.argv[2],[]): print(' | '.join(r))
    else:
        print(info(p)[:1500])
        print('TABLES',{k:(len(v)-1,v[0]) for k,v in tables(p).items()})
        print('JOBS',jobs(p))
