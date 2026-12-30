#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <zip.h>
#include "bundle.h"

static void invalid_zip(const char *entry, const char *content) {
    zipFile z = zipOpen("bad.zip", APPEND_STATUS_CREATE);
    assert(z && zipOpenNewFileInZip(z, entry, NULL, NULL, 0, NULL, 0, NULL, 0, 0) == ZIP_OK);
    assert(zipWriteInFileInZip(z, content, (unsigned)strlen(content)) == ZIP_OK);
    assert(zipCloseFileInZip(z) == ZIP_OK && zipClose(z, NULL) == ZIP_OK);
    char file[SAVE_FILE_MAX], err[256];
    assert(!bundle_import("worlds", "bad.zip", file, sizeof file, err, sizeof err));
}

int main(void) {
    SaveData s = { .name = "Hill", .file = "Hill.wlw", .seed = 42, .px = 12.25f };
    char err[256], zip[96], file[SAVE_FILE_MAX];
    s.inv[1] = (ItemStack){ ITEM_STICK, 9 };
    assert(save_data_add_edit(&s, -17, 2, 4, BLOCK_GRASS));
    assert(!save_write("worlds", &s, err, sizeof err));
    assert(bundle_export("worlds", s.file, zip, sizeof zip, err, sizeof err));
    assert(!strcmp(zip, "Hill.wlw.zip"));
    assert(bundle_export("worlds", s.file, zip, sizeof zip, err, sizeof err));
    assert(!strcmp(zip, "Hill.wlw-2.zip"));
    save_data_free(&s);

    assert(bundle_import("worlds", "worlds/exports/Hill.wlw.zip", file, sizeof file, err, sizeof err));
    assert(!strcmp(file, "Hill_2.wlw"));
    assert(!save_read("worlds", file, &s, err, sizeof err));
    assert(s.seed == 42 && s.px == 12.25f && s.inv[1].id == ITEM_STICK && s.inv[1].count == 9);
    assert(s.edit_count == 1 && s.edits[0].x == -17 && s.edits[0].id == BLOCK_GRASS);
    save_data_free(&s);
    invalid_zip("../Hill.wlw", "bad");
    invalid_zip("world.wlw", "WLDW");
    assert(!bundle_import("worlds", "worlds/Hill.wlw", file, sizeof file, err, sizeof err));
    SaveInfo list[4];
    assert(save_list("worlds", list, 4) == 2);

    /* Valid header, truncated inventory. Never replace a good save with it. */
    FILE *from = fopen("worlds/Hill_2.wlw", "rb"), *to = fopen("worlds/Hill.wlw.tmp", "wb");
    unsigned char buf[128];
    assert(from && to && fread(buf, 1, sizeof buf, from) == sizeof buf);
    assert(fwrite(buf, 1, sizeof buf, to) == sizeof buf);
    fclose(from);
    fclose(to);
    assert(!save_recover_tmp("worlds", "Hill.wlw", err, sizeof err));
    assert(!save_read("worlds", "Hill.wlw", &s, err, sizeof err));
    save_data_free(&s);
    assert(!rename("worlds/Hill_2.wlw", "worlds/Hill.wlw.tmp"));
    assert(save_recover_tmp("worlds", "Hill.wlw", err, sizeof err));
    assert(!save_read("worlds", "Hill.wlw", &s, err, sizeof err));
    s.seed = 43;
    assert(!save_write("worlds", &s, err, sizeof err));
    s.seed = 44;
    assert(!save_write("worlds", &s, err, sizeof err));
    save_data_free(&s);
    assert(!save_read("worlds", "Hill.wlw.bak", &s, err, sizeof err) && s.seed == 43);
    save_data_free(&s);
    assert(!save_read("worlds", "Hill.wlw.bak2", &s, err, sizeof err) && s.seed == 42);
    save_data_free(&s);
    puts("Bundle and recovery tests passed");
    return 0;
}
