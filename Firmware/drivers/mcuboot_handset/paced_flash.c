/* Split MCUboot scratch-swap I/O without changing its journal or geometry.
 * Wait for each real operation to finish before allowing the rail to recover. */
#include <zephyr/kernel.h>
#include <zephyr/storage/flash_map.h>
#include <zephyr/sys/util.h>
#include <errno.h>

void mcuboot_watchdog_feed(void);
int __real_flash_area_read(const struct flash_area *, off_t, void *, size_t);
int __real_flash_area_write(const struct flash_area *, off_t, const void *, size_t);
int __real_flash_area_erase(const struct flash_area *, off_t, size_t);

enum {
    READ_BYTES = 128,
    WRITE_BYTES = 128,
    NOR_SECTOR_BYTES = 4096,
    MCU_PAGE_BYTES = 2048,
    READ_REST_MS = 6,
    WRITE_REST_MS = 10,
    ERASE_REST_MS = 180,
};

static bool fits(const struct flash_area *fa, off_t off, size_t len)
{
    return off >= 0 && (size_t)off <= fa->fa_size && len <= fa->fa_size - (size_t)off;
}

static void recover_supply(int32_t ms)
{
    mcuboot_watchdog_feed();
    (void)k_msleep(ms);
}

int __wrap_flash_area_read(const struct flash_area *fa, off_t off, void *dst, size_t len)
{
    if (!fits(fa, off, len)) {
        return -EINVAL;
    }
    /* Slot 0 is on-chip flash. Its normal boot hash needs no NOR
     * recovery interval. Keep external reads and all mutations paced. */
    if (fa->fa_id == PARTITION_ID(slot0_partition)) {
        int rc = __real_flash_area_read(fa, off, dst, len);
        if (rc == 0) {
            mcuboot_watchdog_feed();
        }
        return rc;
    }
    for (size_t done = 0; done < len;) {
        size_t count = MIN(len - done, READ_BYTES);
        int rc = __real_flash_area_read(fa, off + done, (uint8_t *)dst + done, count);
        if (rc != 0) {
            return rc;
        }
        recover_supply(READ_REST_MS);
        done += count;
    }
    return 0;
}

int __wrap_flash_area_write(const struct flash_area *fa, off_t off, const void *src, size_t len)
{
    if (!fits(fa, off, len)) {
        return -EINVAL;
    }
    for (size_t done = 0; done < len;) {
        size_t count = MIN(len - done, WRITE_BYTES);
        int rc = __real_flash_area_write(fa, off + done, (const uint8_t *)src + done, count);
        if (rc != 0) {
            return rc;
        }
        recover_supply(WRITE_REST_MS);
        done += count;
    }
    return 0;
}

int __wrap_flash_area_erase(const struct flash_area *fa, off_t off, size_t len)
{
    size_t unit = fa->fa_id == PARTITION_ID(slot0_partition) ?
                  MCU_PAGE_BYTES : NOR_SECTOR_BYTES;
    if (!fits(fa, off, len) || off % unit != 0 || len % unit != 0) {
        return -EINVAL;
    }
    for (size_t done = 0; done < len; done += unit) {
        int rc = __real_flash_area_erase(fa, off + done, unit);
        if (rc != 0) {
            return rc;
        }
        recover_supply(ERASE_REST_MS);
    }
    return 0;
}
