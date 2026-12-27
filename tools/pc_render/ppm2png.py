import sys, glob, os
from PIL import Image
d = sys.argv[1] if len(sys.argv) > 1 else '.'
n = 0
for p in glob.glob(os.path.join(d, '*.ppm')):
    Image.open(p).save(p[:-4] + '.png', compress_level=4)
    n += 1
print('converted', n, 'PPM -> PNG')