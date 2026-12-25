#!/bin/bash
# sheet.sh out.png columns width files... : several pictures on one sheet
python - "$@" <<'E2'
import sys
from PIL import Image
o,c,w=sys.argv[1],int(sys.argv[2]),int(sys.argv[3]);I=[Image.open(f).convert('RGB') for f in sys.argv[4:]]
h=I[0].height*w//I[0].width;S=Image.new('RGB',(w*c,h*((len(I)+c-1)//c)))
for k,i in enumerate(I): S.paste(i.resize((w,h),Image.LANCZOS),(k%c*w,k//c*h))
S.save(o)
E2
