#include "talweg_ftl.h"
#include <errno.h>
#include <sys/stat.h>
#include <stdio.h>
#include <string.h>

extern int cmd_format(int argc, char **argv);
extern int cmd_inspect(int argc, char **argv);
extern int cmd_heatmap(int argc, char **argv);
extern int cmd_bench(int argc, char **argv);
extern int cmd_crash(int argc, char **argv);
extern int cmd_policy_preview(int argc, char **argv);
extern int talweg_server_run(talweg_ftl_t *ftl, const char *socket_path);

static void print_usage(const char *prog) {
    printf("Talweg: High-Assurance Flash Translation Layer & Virtual Solid-State Engine\n");
    printf("Usage: %s <subcommand> [options]\n\n", prog);
    printf("Subcommands:\n");
    printf("  format       Format raw flash media storage image\n");
    printf("  serve        Launch Talweg storage daemon server\n");
    printf("  inspect      Query live controller status and wear metrics\n");
    printf("  heatmap      Show live aggregate wear and an illustrative ANSI preview\n");
    printf("  bench        Run high-throughput synthetic block I/O benchmarks\n");
    printf("  crash-drill  Execute Monte Carlo power-cut recovery verification\n");
    printf("  policy-preview  Replay bounded synthetic policies without media or sockets\n");
    printf("  version      Display version and build metadata\n\n");
    printf("Run '%s --help' or '%s <subcommand> --help' to show this command list.\n", prog, prog);
}

static int cmd_serve_entry(int argc, char **argv) {
    const char *socket_path = "/tmp/talweg.sock";
    const char *media_path = "storage.flash";

    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--socket") == 0 && i + 1 < argc) {
            socket_path = argv[++i];
        } else if (strcmp(argv[i], "--media") == 0 && i + 1 < argc) {
            media_path = argv[++i];
        }
    }

    talweg_geometry_t geom;
    memset(&geom, 0, sizeof(geom));
    geom.channels = 4;
    geom.dies_per_channel = 2;
    geom.planes_per_die = 2;
    geom.blocks_per_plane = 16;
    geom.total_blocks = 256;
    geom.pages_per_block = 64;
    geom.page_size = 4096;
    geom.oob_size = 128;
    geom.total_pages = geom.total_blocks * geom.pages_per_block;
    geom.user_lba_count = 10000;

    talweg_flash_dev_t *dev = NULL;
    int rc = talweg_media_open(&dev, media_path, NULL);
    if (rc != TALWEG_OK) {
        struct stat existing;
        if (lstat(media_path, &existing) == 0 || errno != ENOENT) {
            fprintf(stderr, "Fatal: Could not open %s (status %d); will not replace existing media.\n",
                    media_path, rc);
            return 1;
        }

        printf("Media file '%s' not found. Creating new flash media...\n", media_path);
        /* Another process can claim this path after the check above. */
        rc = talweg_media_create_new(media_path, &geom);
        if (rc != TALWEG_OK) {
            fprintf(stderr, "Fatal: Could not create new flash media at %s (status %d)\n",
                    media_path, rc);
            return 1;
        }
        rc = talweg_media_open(&dev, media_path, NULL);
        if (rc != TALWEG_OK) {
            fprintf(stderr, "Fatal: Could not initialize flash media (status %d)\n", rc);
            return 1;
        }
    }

    talweg_ftl_config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.geom = dev->geom;
    cfg.gc_policy = TALWEG_GC_COST_BENEFIT;

    talweg_ftl_t *ftl = NULL;
    talweg_ftl_init(&ftl, &cfg);
    talweg_ftl_attach_media(ftl, dev);

    int s_rc = talweg_server_run(ftl, socket_path);

    talweg_ftl_free(ftl);
    talweg_media_close(dev);
    return s_rc;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        print_usage(argv[0]);
        return 1;
    }

    const char *subcmd = argv[1];
    if (argc == 2 && (strcmp(subcmd, "-h") == 0 || strcmp(subcmd, "--help") == 0 ||
                      strcmp(subcmd, "help") == 0)) {
        print_usage(argv[0]);
        return 0;
    }
    if (argc == 3 && (strcmp(argv[2], "-h") == 0 || strcmp(argv[2], "--help") == 0) &&
        (strcmp(subcmd, "format") == 0 || strcmp(subcmd, "serve") == 0 ||
         strcmp(subcmd, "inspect") == 0 || strcmp(subcmd, "heatmap") == 0 ||
         strcmp(subcmd, "bench") == 0 || strcmp(subcmd, "crash-drill") == 0 ||
         strcmp(subcmd, "version") == 0)) {
        print_usage(argv[0]);
        return 0;
    }
    int sub_argc = argc - 2;
    char **sub_argv = argv + 2;

    if (strcmp(subcmd, "format") == 0) {
        return cmd_format(sub_argc, sub_argv);
    } else if (strcmp(subcmd, "serve") == 0) {
        return cmd_serve_entry(sub_argc, sub_argv);
    } else if (strcmp(subcmd, "inspect") == 0) {
        return cmd_inspect(sub_argc, sub_argv);
    } else if (strcmp(subcmd, "heatmap") == 0) {
        return cmd_heatmap(sub_argc, sub_argv);
    } else if (strcmp(subcmd, "bench") == 0) {
        return cmd_bench(sub_argc, sub_argv);
    } else if (strcmp(subcmd, "crash-drill") == 0) {
        return cmd_crash(sub_argc, sub_argv);
    } else if (strcmp(subcmd, "policy-preview") == 0) {
        return cmd_policy_preview(sub_argc, sub_argv);
    } else if (strcmp(subcmd, "version") == 0 || strcmp(subcmd, "-v") == 0 || strcmp(subcmd, "--version") == 0) {
        printf("talweg v1.0.0 (ATS2-Postiats / C17 Core)\n");
        printf("High-Assurance Solid-State Storage Controller & FTL Firmware Engine\n");
        return 0;
    } else {
        fprintf(stderr, "Unknown subcommand: %s\n", subcmd);
        print_usage(argv[0]);
        return 1;
    }
}
