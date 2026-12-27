// gcc -I Test -I Ft3683gDxe Test/test.c Ft3683gDxe/Protocol.c
#include <assert.h>
#include <stdio.h>
#include "Ft3683g.h"
int main(void) {
  UINT8 b[FT_DATA_LEN] = {0}; FT_TOUCH t;
  assert(FtCrc((const UINT8 *)"123456789", 9) == 0x6F91);   /* CRC-16/MCRF4XX */
  b[1] = 0x21; b[4] = 0x81; b[5] = 0x23; b[6] = 0x34; b[7] = 0x56;
  assert(FtParse(b, -1, &t) && t.Down && t.Id == 3 && t.X == 0x123 && t.Y == 0x456);
  assert(FtParse(b, 5, &t) && !t.Down);                    /* tracked finger gone */
  b[4] = 0x41; assert(FtParse(b, 3, &t) && !t.Down);       /* lift */
  b[1] = 0x31; assert(!FtParse(b, -1, &t));                /* wrong protocol */
  b[1] = b[2] = b[3] = b[4] = 0xFF; assert(FtParse(b, 3, &t) && !t.Down);
  puts("all tests passed");
  return 0;
}
