#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace glb {

using FileReader = std::function<bool(const std::string &path, std::vector<uint8_t> &out)>;

struct Primitive {
    std::vector<float> pos;
    std::vector<float> normal;
    std::vector<float> uv;
    std::vector<uint32_t> idx;
    int material = -1;
};

struct Mesh {
    std::string name;
    std::vector<Primitive> prims;
};

struct Node {
    std::string name;
    int mesh = -1;
    float local[16];
    std::vector<int> children;
};

struct Material {
    std::string name;
    int baseColorTexture = -1;
    float baseColor[4] = {1, 1, 1, 1};
    bool doubleSided = false;
    int alphaMode = 0;
    float alphaCutoff = 0.5f;
};

struct Image {
    std::string name, uri, mime;
    std::vector<uint8_t> data;
};

class Model {
public:
    bool
    load(const std::string &path, std::string *err = nullptr, const FileReader &rd = FileReader());
    bool loadFromMemory(const std::vector<uint8_t> &data,
                        const std::string &basePath,
                        std::string *err = nullptr,
                        const FileReader &rd = FileReader());
    std::vector<Mesh> meshes;
    std::vector<Node> nodes;
    std::vector<Material> materials;
    std::vector<Image> images;
    std::vector<int> textureImage;
    std::vector<int> roots;

    void
    forEachPrimitive(const std::function<void(const Primitive &, const float *world)> &fn) const;
};

} // namespace glb
