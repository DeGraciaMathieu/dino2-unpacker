#pragma once

#include <QImage>

#include <string>

#include "Model.h"

namespace GltfWriter {

/// Writes a model, its texture, its skeleton and its animations in a .glb file.
bool write(const Model& model, const QImage& texture, const std::string& path);

/// Quaternion (x, y, z, w) of a rotation in game angles.
std::array<double, 4> quaternion(const Model::Vector& rotation);

} // namespace GltfWriter
