#include "bundle.h"

#include <errno.h>
#include <string.h>
#include <sys/stat.h>
#include <unzip.h>
#include <zip.h>

#define MAX_WORLD_BYTES (96u * 1024u * 1024u)

bool bundle_export(const char *dir, const char *file, char *name, size_t cap, char *err, size_t size) {
    SaveData data;
    char folder[1320], path[1450];
    snprintf(err, size, "Cannot write to the exports folder.");
    if (snprintf(folder, sizeof folder, "%s/exports", dir) >= (int)sizeof folder || !save_ensure_dir(folder))
        return false;
    struct stat st;
    for (int i = 1;; i++) {
        if (i > 9999) return false;
        int n = i == 1 ? snprintf(name, cap, "%s.zip", file) : snprintf(name, cap, "%s-%d.zip", file, i);
        if (n < 0 || n >= (int)cap || snprintf(path, sizeof path, "%s/%s", folder, name) >= (int)sizeof path)
            return false;
        if (stat(path, &st) != 0) {
            if (errno != ENOENT) return false;
            break;
        }
    }
    if (save_read(dir, file, &data, err, size)) return false;
    if (data.edit_count > MAX_WORLD_BYTES / 8) {
        save_data_free(&data);
        snprintf(err, size, "World exceeds the portable edit limit.");
        return false;
    }
    FILE *in = tmpfile();
    bool ready = in && save_portable(in, &data);
    save_data_free(&data);
    if (!ready) {
        if (in) fclose(in);
        return false;
    }
    zipFile zip = zipOpen(path, APPEND_STATUS_CREATE);
    if (!zip) {
        fclose(in);
        return false;
    }
    bool ok = zipOpenNewFileInZip(zip, "world.wlw", NULL, NULL, 0, NULL, 0, NULL, Z_DEFLATED,
                                  Z_DEFAULT_COMPRESSION) == ZIP_OK;
    if (ok) {
        unsigned char buf[32768];
        size_t n, total = 0;
        while ((n = fread(buf, 1, sizeof buf, in))) {
            total += n;
            if (total > MAX_WORLD_BYTES || zipWriteInFileInZip(zip, buf, (unsigned)n) != ZIP_OK) {
                ok = false;
                break;
            }
        }
        if (zipCloseFileInZip(zip) != ZIP_OK || ferror(in)) ok = false;
    }
    fclose(in);
    if (zipClose(zip, NULL) != ZIP_OK) ok = false;
    if (!ok) remove(path);
    return ok;
}

/* Never extract archive paths. Only copy one bounded stream to an anonymous
 * temporary file, check its CRC and parse the whole world before publishing. */
static bool unpack(unzFile zip, FILE *out) {
    unz_global_info64 global;
    unz_file_info64 info;
    char entry[SAVE_FILE_MAX] = { 0 };
    if (unzGetGlobalInfo64(zip, &global) != UNZ_OK || global.number_entry != 1 ||
        unzGoToFirstFile(zip) != UNZ_OK ||
        unzGetCurrentFileInfo64(zip, &info, entry, sizeof entry, NULL, 0, NULL, 0) != UNZ_OK ||
        info.size_filename >= sizeof entry || info.size_filename <= 4 ||
        strlen(entry) != info.size_filename || strpbrk(entry, "/\\:") ||
        strcmp(entry + info.size_filename - 4, SAVE_EXT) || info.uncompressed_size > MAX_WORLD_BYTES ||
        (info.flag & 1) || unzOpenCurrentFile(zip) != UNZ_OK)
        return false;
    unsigned char buf[32768];
    int n;
    size_t total = 0;
    while ((n = unzReadCurrentFile(zip, buf, sizeof buf)) > 0) {
        total += (size_t)n;
        if (total > MAX_WORLD_BYTES || fwrite(buf, 1, n, out) != (size_t)n) break;
    }
    return unzCloseCurrentFile(zip) == UNZ_OK && n == 0 && total == info.uncompressed_size &&
           fseek(out, 0, SEEK_SET) == 0;
}

bool bundle_import(const char *dir, const char *path, char *file, size_t cap, char *err, size_t size) {
    snprintf(err, size, "Choose a ZIP containing one .wlw file at the top level (up to 96 MiB).");
    unzFile zip = unzOpen(path);
    if (!zip) return false;
    FILE *tmp = tmpfile();
    bool ok = tmp && unpack(zip, tmp);
    unzClose(zip);
    SaveData data;
    if (ok) ok = save_read_stream(tmp, &data, err, size) == 0;
    if (tmp) fclose(tmp);
    if (!ok) return false;
    save_make_unique_file(dir, data.name, data.file, sizeof data.file);
    if (!data.file[0]) {
        snprintf(err, size, "Cannot create a unique save. Check the saves folder permissions.");
        save_data_free(&data);
        return false;
    }
    ok = save_write(dir, &data, err, size) == 0;
    if (ok) snprintf(file, cap, "%s", data.file);
    save_data_free(&data);
    return ok;
}
