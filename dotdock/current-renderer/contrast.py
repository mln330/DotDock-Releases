def lum(hexnum):
 r=(hexnum>>16)&255;g=(hexnum>>8)&255;b=hexnum&255
 rgb=[(r>>3)*255/31,(g>>2)*255/63,(b>>3)*255/31]
 def L(x): x=x/255;return x/12.92 if x<=.04045 else ((x+.055)/1.055)**2.4
 return sum(w*L(c) for w,c in zip([.2126,.7152,.0722],rgb))
roles={'background':0xE3EAF4,'surface':0xFFFFFF,'hero':0xD3E3F9,'warning':0xFBE2CA,'nav':0xC6DAF9,'disabled':0xC9D6E6,'text':0x0D223E,'secondary':0x294464,'blue':0x164994,'amber':0x843511,'blue outline':0x647995,'amber outline':0xA66236}
def check(a,b,target):
 a0,b0=sorted([lum(roles[a]),lum(roles[b])]);v=(b0+.05)/(a0+.05);print(a,b,round(v,2),target);assert v>=target,(a,b,v)
for bg in ['background','surface','hero','warning','nav','disabled']:
 for fg in ['text','secondary','blue']:
  check(bg,fg,4.5)
check('warning','amber',4.5)
check('background','blue outline',3)
check('surface','blue outline',3)
check('hero','blue outline',3)
check('nav','blue outline',3)
check('background','amber outline',3)
check('warning','amber outline',3)
check('background','blue',4.5)
