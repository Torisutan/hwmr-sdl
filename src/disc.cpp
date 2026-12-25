/* Images of CDs, and the CD drive. The game's CD has its files in the first track and the music as audio in those behind it. Everything that is
   read here can be damaged or something else entirely, so all numbers are checked. */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winioctl.h>
#include <ntddcdrm.h>
#elif defined(__linux__)
#include <fcntl.h>
#include <linux/cdrom.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>
#endif
#include <algorithm>
#include <memory>
#include <string.h>
#include "disc.h"

#define SECTOR 2352             /* bytes of a raw one */
#define FRAMES 588              /* samples for each side in it */
#define DATA 2048               /* bytes of files in it */
#define FOLDER_MAX (4 << 20)
#define TEXT_MAX (1 << 20)      /* of a .cue or .ccd */

typedef struct {
    int number;
    bool audio;
    int64_t start, end;         /* sectors, in its file; end -1 = that of the file */
    int64_t offset;             /* bytes */
    int size;                   /* bytes of a sector in the file */
    size_t file;
} DiscTrack;

typedef struct {
    std::string path;
    bool wave;                  /* a sound file, not sectors */
    bool swap;                  /* the audio has its high byte first */
} DiscFile;

static std::string lower(std::string text)
{
    for (size_t i = 0; i < text.size(); i++)
        text[i] = SDL_tolower((uint8_t)text[i]);
    return text;
}

static bool endsWith(const std::string &path, const char *end)
{
    size_t size = strlen(end);

    return path.size() > size && !SDL_strcasecmp(path.c_str() + path.size() - size, end);
}

static std::string folderOf(const std::string &path)
{
    size_t at = path.find_last_of("/\\");

    return at == std::string::npos ? "." : at == 0 ? "/" : path.substr(0, at);
}

static std::string nameOf(const std::string &path)
{
    size_t at = path.find_last_of("/\\");

    return at == std::string::npos ? path : path.substr(at + 1);
}

static std::string join(const std::string &folder, const std::string &name)
{
    bool ends = !folder.empty() && (folder[folder.size() - 1] == '/' || folder[folder.size() - 1] == '\\');

    return folder + (ends ? "" : "/") + name;
}

bool isFolder(const std::string &path)
{
    SDL_PathInfo info;

    return SDL_GetPathInfo(path.c_str(), &info) && info.type == SDL_PATHTYPE_DIRECTORY;
}

bool isImage(const std::string &path)
{
    static const char *const ends[] = {".cue", ".ccd", ".iso", ".bin", ".img", ".mdf"};

    for (size_t i = 0; i < SDL_arraysize(ends); i++)
        if (endsWith(path, ends[i]))
            return true;
    return false;
}

static bool isSheet(const std::string &path)
{
    return endsWith(path, ".cue") || endsWith(path, ".ccd");
}

/* ---- a folder ---- */

static SDL_EnumerationResult SDLCALL nameAdd(void *data, const char *folder, const char *name)
{
    ((std::vector<std::string> *)data)->push_back(name);
    return SDL_ENUM_CONTINUE;
}

static std::vector<std::string> namesIn(const std::string &folder)
{
    std::vector<std::string> names;

    SDL_EnumerateDirectory(folder.c_str(), nameAdd, &names);
    std::sort(names.begin(), names.end());
    return names;
}

class FolderSource : public Source {
public:
    FolderSource(const std::string &path) : top(path), io(NULL) {}
    ~FolderSource() { if (io) SDL_CloseIO(io); }

    bool Root(Item *item)
    {
        item->folder = true;
        item->size = 0;
        item->path = top;
        return true;
    }

    void List(const Item &folder, std::vector<Item> *items)
    {
        std::vector<std::string> names = namesIn(folder.path);

        for (size_t i = 0; i < names.size(); i++) {
            SDL_PathInfo info;
            Item item;

            item.name = names[i];
            item.path = join(folder.path, names[i]);
            item.sector = 0;
            if (!SDL_GetPathInfo(item.path.c_str(), &info) || (info.type != SDL_PATHTYPE_DIRECTORY && info.type != SDL_PATHTYPE_FILE))
                continue;
            item.folder = info.type == SDL_PATHTYPE_DIRECTORY;
            item.size = info.size;
            items->push_back(item);
        }
    }

    bool Read(const Item &file, int64_t at, void *data, int size)
    {
        if (!io || opened != file.path) {
            if (io)
                SDL_CloseIO(io);
            io = SDL_IOFromFile(file.path.c_str(), "rb");
            opened = file.path;
        }
        return io && SDL_SeekIO(io, at, SDL_IO_SEEK_SET) == at && SDL_ReadIO(io, data, size) == (size_t)size;
    }

    std::string top, opened;
    SDL_IOStream *io;
};

Source *folderOpen(const std::string &path)
{
    return isFolder(path) ? new FolderSource(path) : NULL;
}

/* ---- audio ---- */

/* The sectors of an audio track, from wherever they come. */
class SectorMusic : public MusicFile {
public:
    SectorMusic() { rate = 44100; sector = end = 0; at = have = 0; }
    virtual bool Sectors(int64_t sector, int count, short *out) = 0;

    int Read(short *samples, int frames)
    {
        int done = 0;

        while (done < frames) {
            int count;

            if (at == have) {
                count = (int)std::min<int64_t>(end - sector, MOST);
                if (count <= 0 || !Sectors(sector, count, buffer))
                    break;
                sector += count;
                at = 0;
                have = count * FRAMES;
            }
            count = std::min(frames - done, have - at);
            memcpy(samples + done * 2, buffer + at * 2, count * 4);
            at += count;
            done += count;
        }
        return done;
    }

    enum { MOST = 16 };
    int64_t sector, end;
    int at, have;
    short buffer[MOST * FRAMES * 2];
};

class ImageMusic : public SectorMusic {
public:
    ImageMusic() { io = NULL; swap = false; }
    ~ImageMusic() { if (io) SDL_CloseIO(io); }

    bool Sectors(int64_t from, int count, short *out)
    {
        int64_t place = offset + (from - first) * size;
        int i;

        for (i = 0; i < count; i++) {
            if (i == 0 || size != SECTOR)
                if (SDL_SeekIO(io, place + (int64_t)i * size, SDL_IO_SEEK_SET) < 0)
                    return false;
            if (SDL_ReadIO(io, out + i * FRAMES * 2, SECTOR) != SECTOR)
                return false;
        }
        for (i = 0; swap != (SDL_BYTEORDER == SDL_BIG_ENDIAN) && i < count * FRAMES * 2; i++)
            out[i] = SDL_Swap16(out[i]);
        return true;
    }

    SDL_IOStream *io;
    int64_t offset, first;
    int size;
    bool swap;
};

/* A part of a sound file. */
class PartMusic : public MusicFile {
public:
    PartMusic(MusicFile *file, int64_t from, int64_t count) : inner(file), skip(from), left(count) { rate = file->rate; }
    ~PartMusic() { delete inner; }

    int Read(short *samples, int frames)
    {
        int got;

        while (skip > 0) {
            got = inner->Read(samples, (int)std::min<int64_t>(skip, frames));
            if (got <= 0)
                return 0;
            skip -= got;
        }
        if (left >= 0)
            frames = (int)std::min<int64_t>(left, frames);
        got = frames > 0 ? inner->Read(samples, frames) : 0;
        if (left >= 0 && got > 0)
            left -= got;
        return got;
    }

    MusicFile *inner;
    int64_t skip, left;         /* left -1 = all */
};

/* ---- an image ---- */

static bool textRead(const std::string &path, std::vector<std::string> *lines)
{
    SDL_IOStream *io = SDL_IOFromFile(path.c_str(), "rb");
    std::string text, line;
    char part[4096];
    size_t got;

    if (!io)
        return false;
    while (text.size() < TEXT_MAX && (got = SDL_ReadIO(io, part, sizeof(part))) > 0)
        text.append(part, got);
    SDL_CloseIO(io);
    if (!text.compare(0, 3, "\xef\xbb\xbf"))
        text.erase(0, 3);
    for (size_t i = 0; i <= text.size(); i++) {
        if (i == text.size() || text[i] == '\n' || text[i] == '\r') {
            if (line.find_first_not_of(" \t") != std::string::npos)
                lines->push_back(line.substr(line.find_first_not_of(" \t")));
            line.clear();
        } else
            line += text[i];
    }
    return true;
}

class ImageSource : public Source {
public:
    ImageSource() : io(NULL) {}
    ~ImageSource() { if (io) SDL_CloseIO(io); }

    /* A file that a sheet names: beside it, in any case; else the one that is called as the sheet is. */
    std::string Beside(const std::string &sheet, const std::string &wanted)
    {
        std::string folder = folderOf(sheet), stem = nameOf(sheet), name = lower(nameOf(wanted));
        std::vector<std::string> names = namesIn(folder);
        size_t i;

        for (i = 0; i < names.size(); i++)
            if (lower(names[i]) == name)
                return join(folder, names[i]);
        stem = lower(stem.substr(0, stem.size() - 4));
        for (i = 0; i < names.size(); i++) {
            name = lower(names[i]);
            if (name == stem + ".bin" || name == stem + ".img" || name == stem + ".iso")
                return join(folder, names[i]);
        }
        return "";
    }

    bool Cue(const std::string &sheet, std::string *error)
    {
        std::vector<std::string> lines;
        size_t i;

        if (!textRead(sheet, &lines)) {
            *error = "Could not read " + sheet + ".";
            return false;
        }
        for (i = 0; i < lines.size(); i++) {
            const std::string &line = lines[i];
            char kind[32];
            int number, m, s, f;

            if (!SDL_strncasecmp(line.c_str(), "FILE", 4)) {
                size_t from = line.find('"'), to = line.rfind('"');
                DiscFile file;
                std::string name, type;

                if (from != std::string::npos && to > from) {
                    name = line.substr(from + 1, to - from - 1);
                    type = lower(line.substr(to + 1));
                } else {
                    from = line.find_first_not_of(" \t", 4);
                    to = line.find_last_not_of(" \t");
                    to = line.find_last_of(" \t", to);
                    if (from == std::string::npos || to == std::string::npos || to <= from)
                        continue;
                    name = line.substr(from, to - from);
                    type = lower(line.substr(to));
                }
                file.path = Beside(sheet, name);
                file.wave = type.find("binary") == std::string::npos && type.find("motorola") == std::string::npos;
                file.swap = type.find("motorola") != std::string::npos;
                if (file.path.empty()) {
                    *error = "The file " + nameOf(name) + " is missing. It belongs to " + nameOf(sheet) + " and has to be in the same folder.";
                    return false;
                }
                files.push_back(file);
            } else if (!SDL_strncasecmp(line.c_str(), "TRACK", 5) && sscanf(line.c_str() + 5, "%d %31s", &number, kind) == 2 && !files.empty()) {
                const char *size = strchr(kind, '/');
                DiscTrack track;

                track.number = number;
                track.audio = !SDL_strcasecmp(kind, "AUDIO");
                track.size = size ? atoi(size + 1) : SECTOR;
                if (track.size < DATA || track.size > 2448)
                    track.size = SECTOR;
                track.start = -1;
                track.end = -1;
                track.offset = 0;
                track.file = files.size() - 1;
                tracks.push_back(track);
            } else if (!SDL_strncasecmp(line.c_str(), "INDEX", 5) && sscanf(line.c_str() + 5, "%d %d:%d:%d", &number, &m, &s, &f) == 4 &&
                       number == 1 && !tracks.empty() && m >= 0 && m < 1000 && s >= 0 && s < 60 && f >= 0 && f < 75)
                tracks.back().start = (m * 60 + s) * 75 + f;
        }
        return Finish(error, sheet);
    }

    /* CloneCD: all sectors are raw and in one file. */
    bool Ccd(const std::string &sheet, std::string *error)
    {
        std::vector<std::string> lines;
        int point = -1, control = 0;
        int64_t leadOut = -1;
        DiscFile file;

        if (!textRead(sheet, &lines)) {
            *error = "Could not read " + sheet + ".";
            return false;
        }
        file.path = Beside(sheet, sheet.substr(0, sheet.size() - 4) + ".img");
        file.wave = file.swap = false;
        if (file.path.empty()) {
            *error = "The .img file that belongs to " + nameOf(sheet) + " is missing. It has to be in the same folder.";
            return false;
        }
        files.push_back(file);
        for (size_t i = 0; i < lines.size(); i++) {
            const char *line = lines[i].c_str();

            if (line[0] == '[')
                point = -1;
            else if (!SDL_strncasecmp(line, "Point=", 6))
                point = (int)strtol(line + 6, NULL, 0);
            else if (!SDL_strncasecmp(line, "Control=", 8))
                control = (int)strtol(line + 8, NULL, 0);
            else if (!SDL_strncasecmp(line, "PLBA=", 5) && point >= 1 && point <= 99) {
                DiscTrack track = {point, !(control & 4), atoi(line + 5), -1, 0, SECTOR, 0};

                tracks.push_back(track);
            } else if (!SDL_strncasecmp(line, "PLBA=", 5) && point == 0xa2)
                leadOut = atoi(line + 5);
        }
        std::stable_sort(tracks.begin(), tracks.end(), [](const DiscTrack &a, const DiscTrack &b) { return a.start < b.start; });
        if (!Finish(error, sheet))
            return false;
        if (leadOut > tracks.back().start)
            tracks.back().end = leadOut;
        return true;
    }

    /* Where each track ends, and its place in the file: sectors of different sizes can follow each other. */
    bool Finish(std::string *error, const std::string &sheet)
    {
        for (size_t i = 0; i < tracks.size(); i++) {
            DiscTrack &track = tracks[i];

            if (track.start < 0) {
                tracks.clear();
                break;
            }
            if (i && tracks[i - 1].file == track.file) {
                if (track.start < tracks[i - 1].start) {
                    tracks.clear();
                    break;
                }
                tracks[i - 1].end = track.start;
                track.offset = tracks[i - 1].offset + (track.start - tracks[i - 1].start) * tracks[i - 1].size;
            } else
                track.offset = track.start * track.size;
        }
        if (tracks.empty())
            *error = nameOf(sheet) + " is damaged or not a list of the tracks of a CD.";
        return !tracks.empty();
    }

    bool Sheet(const std::string &path, std::string *error)
    {
        files.clear();
        tracks.clear();
        return endsWith(path, ".ccd") ? Ccd(path, error) : Cue(path, error);
    }

    bool Open(const std::string &path, std::string *error)
    {
        std::string image = path, unused;

        if (isSheet(path)) {
            if (!Sheet(path, error))
                return false;
            image = files[tracks[0].file].path;
        } else {
            std::vector<std::string> names = namesIn(folderOf(path));
            bool found = false;

            for (size_t i = 0; i < names.size() && !found; i++) {       /* the sheet that belongs to it */
                if (isSheet(names[i]) && Sheet(join(folderOf(path), names[i]), &unused))
                    for (size_t j = 0; j < files.size(); j++)
                        found = found || lower(nameOf(files[j].path)) == lower(nameOf(path));
            }
            if (found)
                image = files[tracks[0].file].path;
            else {
                files.clear();
                tracks.clear();
            }
        }
        if (!tracks.empty() && tracks[0].audio)
            return true;                /* only music */
        io = SDL_IOFromFile(image.c_str(), "rb");
        if (!io) {
            *error = "Could not open " + image + ".";
            return false;
        }
        if (!Volume() && tracks.empty()) {
            *error = nameOf(path) + " is not a disc image the game can read.";
            return false;
        }
        return true;
    }

    /* Find the file system: how large the sectors are, and where the first folder is. Longer names are in a second one, which is preferred. */
    bool Volume()
    {
        static const int kinds[][2] = {{2048, 0}, {2352, 16}, {2352, 24}, {2448, 16}, {2448, 24}, {2336, 8}};
        uint8_t data[DATA];
        size_t i;
        int j;

        for (i = 0; i < SDL_arraysize(kinds); i++) {
            size = kinds[i][0];
            skip = kinds[i][1];
            if (Sector(16, data) && !memcmp(data + 1, "CD001", 5))
                break;
        }
        rootSize = 0;
        wide = false;
        if (i == SDL_arraysize(kinds))
            return false;
        for (j = 16; j < 48 && Sector(j, data) && !memcmp(data + 1, "CD001", 5) && data[0] != 255; j++) {
            bool joliet = data[0] == 2 && data[88] == '%' && data[89] == '/' && (data[90] == '@' || data[90] == 'C' || data[90] == 'E');

            if ((data[0] == 1 && !rootSize) || (joliet && !wide)) {
                rootSector = Number(data + 156 + 2);
                rootSize = Number(data + 156 + 10);
                wide = joliet;
            }
        }
        return rootSize > 0;
    }

    static uint32_t Number(const uint8_t *p)
    {
        return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
    }

    bool Sector(uint32_t sector, uint8_t *data)
    {
        int64_t place = (int64_t)sector * size + skip;

        return SDL_SeekIO(io, place, SDL_IO_SEEK_SET) == place && SDL_ReadIO(io, data, DATA) == DATA;
    }

    bool Root(Item *item)
    {
        if (!io || !rootSize)
            return false;
        item->folder = true;
        item->sector = rootSector;
        item->size = rootSize;
        return true;
    }

    std::string Name(const uint8_t *p, int length)
    {
        std::string name;
        int i;

        if (wide) {
            for (i = 0; i + 1 < length; i += 2) {
                char utf[5] = "";

                *SDL_UCS4ToUTF8(p[i] << 8 | p[i + 1], utf) = 0;
                name += utf;
            }
        } else
            name.assign((const char *)p, length);
        if (name.find(';') != std::string::npos)
            name.erase(name.find(';'));
        while (!name.empty() && name[name.size() - 1] == '.')
            name.erase(name.size() - 1);
        return name;
    }

    void List(const Item &folder, std::vector<Item> *items)
    {
        uint8_t data[DATA];
        int64_t at;

        for (at = 0; at < folder.size && at < FOLDER_MAX; at += DATA) {
            int i;

            if (!Sector(folder.sector + (uint32_t)(at / DATA), data))
                return;
            for (i = 0; i + 34 <= DATA && data[i] >= 34 && i + data[i] <= DATA; i += data[i]) {
                const uint8_t *p = data + i;
                Item item;

                if (p[32] > p[0] - 33 || (p[32] == 1 && p[33] < 2))        /* the folder itself and the one above */
                    continue;
                item.name = Name(p + 33, p[32]);
                item.folder = (p[25] & 2) != 0;
                item.sector = Number(p + 2);
                item.size = Number(p + 10);
                if (!item.name.empty())
                    items->push_back(item);
            }
        }
    }

    bool Read(const Item &file, int64_t at, void *out, int count)
    {
        uint8_t data[DATA];

        while (count > 0) {
            int from = (int)(at % DATA), part = std::min(count, DATA - from);

            if (!Sector(file.sector + (uint32_t)(at / DATA), data))
                return false;
            memcpy(out, data + from, part);
            out = (char *)out + part;
            at += part;
            count -= part;
        }
        return true;
    }

    const DiscTrack *Find(int number)
    {
        for (size_t i = 0; i < tracks.size(); i++)
            if (tracks[i].number == number && tracks[i].audio)
                return &tracks[i];
        return NULL;
    }

    bool HasTrack(int number) { return Find(number) != NULL; }
    bool HasTracks() { return !tracks.empty(); }

    MusicFile *Track(int number)
    {
        const DiscTrack *track = Find(number);
        ImageMusic *music;
        int64_t bytes;

        if (!track)
            return NULL;
        if (files[track->file].wave) {
            MusicFile *file = musicOpen(files[track->file].path.c_str());

            return file ? new PartMusic(file, track->start * file->rate / 75, track->end < 0 ? -1 : (track->end - track->start) * file->rate / 75) : NULL;
        }
        music = new ImageMusic;
        music->io = SDL_IOFromFile(files[track->file].path.c_str(), "rb");
        bytes = music->io ? SDL_GetIOSize(music->io) - track->offset : 0;
        music->offset = track->offset;
        music->sector = music->first = track->start;
        music->size = track->size;
        music->swap = files[track->file].swap;
        music->end = track->start + bytes / track->size;
        if (track->end >= 0 && track->end < music->end)
            music->end = track->end;
        if (music->end <= music->sector) {
            delete music;
            return NULL;
        }
        return music;
    }

    std::vector<DiscFile> files;
    std::vector<DiscTrack> tracks;      /* none = there is no sheet */
    SDL_IOStream *io;
    int size, skip;             /* bytes of a sector, and before the data in it */
    uint32_t rootSector, rootSize;
    bool wide;                  /* the names have 16 bits for a letter */
};

Source *imageOpen(const std::string &path, std::string *error)
{
    ImageSource *image = new ImageSource;

    if (image->Open(path, error))
        return image;
    delete image;
    return NULL;
}

/* ---- the drive ---- */

#if defined(_WIN32) || defined(__linux__)

/* The drive itself: its table of contents and the sectors of an audio track. */
class Drive {
public:
#ifdef _WIN32
    Drive() { handle = INVALID_HANDLE_VALUE; }
    ~Drive() { if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle); }

    bool Open(const std::string &path)
    {
        wchar_t top[] = L"X:\\", device[] = L"\\\\.\\X:";

        if (path.size() < 2 || path[1] != ':' || !SDL_isalpha((uint8_t)path[0]))
            return false;
        top[0] = device[4] = path[0];
        if (GetDriveTypeW(top) != DRIVE_CDROM)
            return false;
        handle = CreateFileW(device, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
        return handle != INVALID_HANDLE_VALUE;
    }

    bool Contents()
    {
        CDROM_TOC toc;
        DWORD got;
        int i;

        memset(&toc, 0, sizeof(toc));
        if (!DeviceIoControl(handle, IOCTL_CDROM_READ_TOC, NULL, 0, &toc, sizeof(toc), &got, NULL) || toc.FirstTrack < 1 || toc.LastTrack > 99)
            return false;
        for (i = 0; i <= toc.LastTrack - toc.FirstTrack + 1; i++) {
            const TRACK_DATA &track = toc.TrackData[i];

            Add(toc.FirstTrack + i, !(track.Control & 4), (track.Address[1] * 60 + track.Address[2]) * 75 + track.Address[3] - 150);
        }
        return true;
    }

    bool Sectors(int64_t sector, int count, short *out)
    {
        RAW_READ_INFO info;
        DWORD got;

        info.DiskOffset.QuadPart = sector * DATA;
        info.SectorCount = count;
        info.TrackMode = CDDA;
        return DeviceIoControl(handle, IOCTL_CDROM_RAW_READ, &info, sizeof(info), out, count * SECTOR, &got, NULL) && got == (DWORD)count * SECTOR;
    }

    HANDLE handle;
#else
    Drive() { handle = -1; }
    ~Drive() { if (handle >= 0) close(handle); }

    /* The device that the folder's file system is on. */
    bool Open(const std::string &path)
    {
        struct stat info;
        char name[64], line[512];
        std::string device;
        FILE *file;

        if (stat(path.c_str(), &info))
            return false;
        SDL_snprintf(name, sizeof(name), "/sys/dev/block/%u:%u/uevent", major(info.st_dev), minor(info.st_dev));
        file = fopen(name, "r");
        while (file && fgets(line, sizeof(line), file))
            if (!strncmp(line, "DEVNAME=", 8))
                device = std::string("/dev/") + std::string(line + 8, strcspn(line + 8, "\n"));
        if (file)
            fclose(file);
        if (device.empty())
            return false;
        handle = open(device.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        return handle >= 0;
    }

    bool Contents()
    {
        struct cdrom_tochdr header;
        int i;

        if (ioctl(handle, CDROMREADTOCHDR, &header) || header.cdth_trk0 < 1 || header.cdth_trk1 > 99)      /* anything but a CD fails here */
            return false;
        for (i = header.cdth_trk0; i <= header.cdth_trk1 + 1; i++) {
            struct cdrom_tocentry entry;

            memset(&entry, 0, sizeof(entry));
            entry.cdte_track = i > header.cdth_trk1 ? CDROM_LEADOUT : i;
            entry.cdte_format = CDROM_LBA;
            if (ioctl(handle, CDROMREADTOCENTRY, &entry))
                return false;
            Add(i, !(entry.cdte_ctrl & CDROM_DATA_TRACK), entry.cdte_addr.lba);
        }
        return true;
    }

    bool Sectors(int64_t sector, int count, short *out)
    {
        struct cdrom_read_audio read;

        memset(&read, 0, sizeof(read));
        read.addr.lba = (int)sector;
        read.addr_format = CDROM_LBA;
        read.nframes = count;
        read.buf = (uint8_t *)out;
        return !ioctl(handle, CDROMREADAUDIO, &read);
    }

    int handle;
#endif

    /* In order; the last one is the end of the CD. */
    void Add(int number, bool audio, int64_t start)
    {
        DiscTrack track = {number, audio, start, -1, 0, SECTOR, 0};

        if (!tracks.empty())
            tracks.back().end = start;
        tracks.push_back(track);
    }

    std::vector<DiscTrack> tracks;
};

class DriveMusic : public SectorMusic {
public:
    bool Sectors(int64_t from, int count, short *out)
    {
        int i, tries;

        for (tries = 0; tries < 3; tries++)
            if (drive->Sectors(from, count, out))
                return true;
        for (i = 0; i < count; i++)             /* a scratch: the others can still be read */
            if (!drive->Sectors(from + i, 1, out + i * FRAMES * 2)) {
                memset(out + i * FRAMES * 2, 0, SECTOR);
                if (++bad > 750)                /* ten seconds: it is not only a scratch */
                    return false;
            }
        return true;
    }

    Drive *drive;
    int bad;
};

class DriveSource : public Source {
public:
    bool Root(Item *item) { return false; }
    void List(const Item &folder, std::vector<Item> *items) {}
    bool Read(const Item &file, int64_t at, void *data, int size) { return false; }
    bool HasTracks() { return true; }

    const DiscTrack *Find(int number)
    {
        for (size_t i = 0; i + 1 < drive.tracks.size(); i++)
            if (drive.tracks[i].number == number && drive.tracks[i].audio && drive.tracks[i].end > drive.tracks[i].start)
                return &drive.tracks[i];
        return NULL;
    }

    bool HasTrack(int number) { return Find(number) != NULL; }

    MusicFile *Track(int number)
    {
        const DiscTrack *track = Find(number);
        DriveMusic *music;

        if (!track)
            return NULL;
        music = new DriveMusic;
        music->drive = &drive;
        music->bad = 0;
        music->sector = track->start;
        music->end = track->end;
        return music;
    }

    Drive drive;
};

Source *driveOpen(const std::string &path)
{
    DriveSource *source = new DriveSource;

    if (source->drive.Open(path) && source->drive.Contents())
        return source;
    delete source;
    return NULL;
}

#else

Source *driveOpen(const std::string &path)
{
    return NULL;
}

#endif
