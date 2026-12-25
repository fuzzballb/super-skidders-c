# cmp.py folder a b names... : how much pictures name_a and name_b differ
import sys,numpy as np
from PIL import Image
for n in sys.argv[4:]:
    a,b=[np.asarray(Image.open(f'{sys.argv[1]}/{n}_{k}.bmp')).astype(int) for k in sys.argv[2:4]]
    d=abs(a-b).max(2);print(n,'biggest difference',d.max(),'points off by more than 2:',(d>2).sum(),'average %.4f'%d.mean())
