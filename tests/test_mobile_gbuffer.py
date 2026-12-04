"""CPU reference checks for the mobile deferred G-buffer's RGBA8 layout."""
import math
import unittest

def normalize(n):
    length = math.sqrt(sum(x*x for x in n))
    return tuple(x/length for x in n)

def sign(x):
    return 1 if x >= 0 else -1

def pack_normal(n):
    x,y,z = (v/sum(abs(q) for q in n) for v in n)
    if z < 0:
        x,y = (1-abs(y))*sign(x), (1-abs(x))*sign(y)
    return tuple(round((v*.5+.5)*255) for v in (x,y))

def unpack_normal(p):
    x,y = (v/255*2-1 for v in p)
    z = 1-abs(x)-abs(y)
    if z < 0:
        x,y = (1-abs(y))*sign(x), (1-abs(x))*sign(y)
    return normalize((x,y,z))

class MobileGBufferTest(unittest.TestCase):
    def test_depth_all_16_bit_values(self):
        for q in range(65536):
            hi,lo = q//256,q%256
            self.assertEqual(round(hi/255*255)*256+round(lo/255*255),q)

    def test_normal_quantization(self):
        for x in range(-5,6):
            for y in range(-5,6):
                for z in range(-5,6):
                    if not (x or y or z): continue
                    n=normalize((x,y,z))
                    decoded=unpack_normal(pack_normal(n))
                    self.assertGreater(sum(a*b for a,b in zip(n,decoded)),.999)

    def test_depth_error_bound(self):
        for far in (480,900,1600):
            for i in range(1001):
                d = far*i/1000
                q = round(d/far*65535)
                self.assertLessEqual(abs(q*far/65535-d),far/65535/2+1e-10)

if __name__ == "__main__":
    unittest.main()
