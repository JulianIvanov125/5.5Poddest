/* Host stub: Latin-1 stands for the default codepage */
#ifndef RBUNICODE_H
#define RBUNICODE_H
static inline unsigned char *iso_decode_ex(const unsigned char *iso,
                                           unsigned char *utf8, int cp,
                                           int count, int size)
{
    (void)cp;
    for (; count > 0 && size > 1; count--, iso++, size--)
    {
        if (*iso < 0x80)
            *utf8++ = *iso;
        else
        {
            *utf8++ = 0xc0 | *iso >> 6;
            *utf8++ = 0x80 | (*iso & 0x3f);
            size--;
        }
    }
    return utf8;
}
#endif
