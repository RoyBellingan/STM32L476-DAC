/* What FatFs calls. */
#include "ff.h"
#include "diskio.h"

#include "sd.hpp"

extern "C" {

DSTATUS disk_status(BYTE pdrv)
{
	return (pdrv == 0u && sd::ready()) ? 0u : STA_NOINIT;
}

DSTATUS disk_initialize(BYTE pdrv)
{
	return (pdrv == 0u && sd::init()) ? 0u : STA_NOINIT;
}

DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count)
{
	for (; pdrv == 0u && count != 0u; count--, sector++, buff += FF_MAX_SS) {
		if (!sd::read(sector, buff)) {
			sd::forget();
			return RES_ERROR;
		}
	}
	return count == 0u ? RES_OK : RES_PARERR;
}

DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count)
{
	for (; pdrv == 0u && count != 0u; count--, sector++, buff += FF_MAX_SS) {
		if (!sd::write(sector, buff)) {
			sd::forget();
			return RES_ERROR;
		}
	}
	return count == 0u ? RES_OK : RES_PARERR;
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *)
{
	/* sd::write() waits until the card has written, so there is nothing to sync. */
	return (pdrv == 0u && cmd == CTRL_SYNC) ? RES_OK : RES_PARERR;
}

}
