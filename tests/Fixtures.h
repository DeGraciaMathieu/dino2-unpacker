#pragma once

#include <QByteArray>
#include <QImage>
#include <QFile>
#include <QList>
#include <QString>

/**
 * Builders for tiny synthetic Dino Crisis 2 files.
 * No game data is stored in the repository.
 */
namespace Fixtures {

constexpr int SECTOR = 0x800;

inline void appendU16(QByteArray& data, unsigned value) {
    data.append(static_cast<char>(value & 0xff));
    data.append(static_cast<char>((value >> 8) & 0xff));
}

inline void appendU32(QByteArray& data, quint32 value) {
    appendU16(data, value & 0xffff);
    appendU16(data, value >> 16);
}

inline QByteArray chunk(int value) {
    return QByteArray(SECTOR, static_cast<char>(value));
}

inline QByteArray padToSector(QByteArray data) {
    while (data.size() % SECTOR != 0) data.append('\0');
    return data;
}

inline bool write(const QString& path, const QByteArray& data) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

inline QByteArray read(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

/// RGB555 palette where colour i has a red component of i % 32 and nothing else.
inline QByteArray redPalette() {
    QByteArray palette;
    for (int i = 0; i < 256; ++i) appendU16(palette, i % 32);
    return palette;
}

/// 8-bit value the converter gives to a 5-bit component.
inline int to8Bit(int value) {
    return (value * 527 + 23) >> 6;
}

struct Entry {
    quint32 type;
    QByteArray payload;
    quint32 address = 0;
    quint32 reserved = 0;
};

/// "dummy header" archive: a directory sector, then sector-aligned payloads.
inline QByteArray archive(const QList<Entry>& entries) {
    QByteArray directory;
    QByteArray payloads;
    for (const Entry& entry : entries) {
        appendU32(directory, entry.type);
        appendU32(directory, static_cast<quint32>(entry.payload.size()));
        appendU32(directory, entry.address);
        appendU32(directory, entry.reserved);
        directory.append(QByteArray(16, '\0'));
        payloads.append(padToSector(entry.payload));
    }
    while (directory.size() < SECTOR) directory.append("dummy header    ");
    return directory + payloads;
}

/// Valid LZSS stream made of literals only.
inline QByteArray packLiterals(const QByteArray& data) {
    QByteArray packed;
    for (int i = 0; i < data.size(); i += 8) {
        packed.append('\xff');
        packed.append(data.mid(i, 8));
    }
    return packed;
}

/// 16 tiles of 64x32 pixels, tile n being filled with colour index n.
inline QByteArray numberedTiles(int count = 16) {
    QByteArray tiles;
    for (int i = 0; i < count; ++i) tiles.append(chunk(i));
    return tiles;
}

constexpr quint32 MESH_ADDRESS = 0x80100000;

/// Mesh with four vertices, one triangle (0 1 2) and one quad (0 1 2 3).
inline QByteArray mesh() {
    const int records = 5; // four vertices and the metadata trailer
    const quint32 vertices = MESH_ADDRESS + 0x30;
    const quint32 normals = vertices + records * 8;
    const quint32 triangles = normals + records * 8;
    const quint32 quads = triangles + 12;

    QByteArray data;
    appendU32(data, vertices);
    appendU32(data, normals);
    appendU32(data, triangles);
    appendU32(data, quads);
    appendU16(data, 1);
    appendU16(data, 1);
    data.append(QByteArray(0x30 - data.size(), '\0'));

    const int positions[records][3] = {{0, 0, 0}, {1000, 0, 0}, {0, -500, 0}, {1000, -500, 250}, {0, 0, 0}};
    for (const auto& p : positions) {
        for (int value : p) appendU16(data, static_cast<quint16>(value));
        appendU16(data, 0);
    }
    for (int i = 0; i < records; ++i) {
        appendU16(data, 0);
        appendU16(data, 0);
        appendU16(data, 4096);
        appendU16(data, 0);
    }
    for (int index : {0, 1, 2}) appendU16(data, index);
    for (int uv : {0, 0, 64, 0, 0, 128}) data.append(static_cast<char>(uv));
    for (int index : {0, 1, 2, 3}) appendU16(data, index);
    for (int uv : {0, 0, 64, 0, 0, 128, 64, 128}) data.append(static_cast<char>(uv));
    return data;
}

inline quint32 size(int width, int height) {
    return static_cast<quint32>(width | (height << 16));
}

/// Lines of an OBJ file that start with the given keyword.
inline QList<QByteArray> objLines(const QByteArray& obj, const QByteArray& keyword) {
    QList<QByteArray> lines;
    for (const QByteArray& line : obj.split('\n')) {
        if (line.startsWith(keyword + ' ')) lines.append(line.trimmed());
    }
    return lines;
}

} // namespace Fixtures
