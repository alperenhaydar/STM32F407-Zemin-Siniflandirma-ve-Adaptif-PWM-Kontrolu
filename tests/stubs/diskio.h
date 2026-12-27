#include <stdint.h>
typedef uint8_t BYTE,DSTATUS;
typedef uint16_t WORD;
typedef uint32_t DWORD,LBA_t;
typedef int DRESULT;
enum {RES_OK,RES_ERROR,RES_WRPRT,RES_NOTRDY,RES_PARERR};
enum {CTRL_SYNC,GET_SECTOR_COUNT,GET_SECTOR_SIZE,GET_BLOCK_SIZE};
#define STA_NOINIT 1
