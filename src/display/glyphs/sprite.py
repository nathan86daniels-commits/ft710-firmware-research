"""FT-710 DISPLAY sprite format (stock routine 0x201358D0, 13 Dec): header u16 w, u16 h, u32 nruns, u32 runs*, u32 pix*;
runs = nruns x (u16 start, u16 count) - start is a pixel index in the w-wide raster; pix = RGB565, all runs in order.
Everything not in a run is transparent."""
import struct
B = 0x20100000
def decode(img, a):
    w, h, n, pr, pp = struct.unpack_from("<HHIII", img, a - B)
    px = {}; k = 0
    for i in range(n):
        s, c = struct.unpack_from("<HH", img, pr - B + 4 * i)
        for j in range(c):
            px[s + j] = struct.unpack_from("<H", img, pp - B + 2 * k)[0]; k += 1
    return w, h, px, n, pr, pp, k
def rgb(c): return ((c >> 11) * 255 // 31, ((c >> 5) & 63) * 255 // 63, (c & 31) * 255 // 31)
