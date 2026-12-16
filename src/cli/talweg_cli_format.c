#include "talweg_flash.h"
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int parse_u32(const char *text, uint32_t *value) {
    if (*text < '0' || *text > '9') return 0;
    char *end;
    errno = 0;
    uintmax_t parsed = strtoumax(text, &end, 10);
    if (errno == ERANGE || *end != '\0' || parsed > UINT32_MAX) return 0;
    *value = (uint32_t)parsed;
    return 1;
}

int cmd_format(int argc, char **argv) {
    const char *out_path = "storage.flash";
    uint32_t total_blocks = 256;
    uint32_t ppb = 64;
    uint32_t ps = 4096;
    uint32_t oob = 128;
    uint32_t channels = 4;
    uint32_t dies = 2;
    uint32_t planes = 2;

    uint32_t user_lba = 0;

    for (int i = 0; i < argc; i++) {
        const char *option = argv[i];
        uint32_t *value = NULL;
        if (strcmp(option, "--blocks") == 0) {
            value = &total_blocks;
        } else if (strcmp(option, "--pages") == 0) {
            value = &ppb;
        } else if (strcmp(option, "--user-lba") == 0) {
            value = &user_lba;
        } else if (strcmp(option, "--output") != 0) {
            fprintf(stderr, "Unknown format option: %s\n", option);
            return 2;
        }

        if (i + 1 == argc || strncmp(argv[i + 1], "--", 2) == 0 || argv[i + 1][0] == '\0') {
            fprintf(stderr, "Missing value for %s\n", option);
            return 2;
        }
        const char *argument = argv[++i];
        if (!value) {
            out_path = argument;
        } else if (!parse_u32(argument, value) || (value != &user_lba && *value == 0)) {
            fprintf(stderr, "Invalid value for %s: %s\n", option, argument);
            return 2;
        }
    }

    talweg_geometry_t geom;
    memset(&geom, 0, sizeof(geom));
    geom.channels = channels;
    geom.dies_per_channel = dies;
    geom.planes_per_die = planes;
    geom.blocks_per_plane = total_blocks / (channels * dies * planes);
    if (geom.blocks_per_plane == 0) geom.blocks_per_plane = 16;
    geom.total_blocks = total_blocks;
    geom.pages_per_block = ppb;
    geom.page_size = ps;
    geom.oob_size = oob;
    geom.total_pages = total_blocks * ppb;
    geom.user_lba_count = user_lba > 0 ? user_lba : ((total_blocks * 7 / 10) * ppb);

    printf("====================================================\n");
    printf(" Talweg Flash Media Formatter\n");
    printf("====================================================\n");
    printf("Target File:        %s\n", out_path);
    printf("Total Flash Blocks: %u\n", geom.total_blocks);
    printf("Pages per Block:    %u\n", geom.pages_per_block);
    printf("User Page Size:     %u bytes\n", geom.page_size);
    printf("OOB Spare Size:     %u bytes\n", geom.oob_size);
    printf("Total Raw Capacity: %.2f MB\n", (double)(geom.total_pages * (ps + oob)) / (1024.0 * 1024.0));
    printf("Usable User LBA:    %u sectors (%.2f MB)\n", geom.user_lba_count, (double)(geom.user_lba_count * ps) / (1024.0 * 1024.0));
    printf("Overprovisioning:   30.0%%\n");
    printf("====================================================\n");

    int rc = talweg_media_create(out_path, &geom);
    if (rc == TALWEG_OK) {
        printf("Success: Media image formatted successfully to %s\n", out_path);
        return 0;
    } else {
        fprintf(stderr, "Error: Failed to format media image (status %d: %s)\n", rc, talweg_status_str(rc));
        return 1;
    }
}
