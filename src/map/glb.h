#pragma once
// glTF 2.0 binary (.glb) loader: node hierarchy, triangle meshes (POSITION, NORMAL, TEXCOORD_0, indices), materials
// and images (embedded bufferView images or external URIs). CPU only, no renderer dependency.
// Every offset/count is bounds-checked; corrupt files fail with an error string.
// Not implemented: skins, morph targets, animations, sparse accessors, KHR_* extensions, non-triangle modes
// (points/lines are skipped; strips and fans are converted to lists).
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace glb {

using FileReader = std::function<bool(const std::string& path, std::vector<uint8_t>& out)>;

struct Primitive {
    std::vector<float> pos;          // xyz per vertex
    std::vector<float> normal;       // xyz per vertex (empty if absent)
    std::vector<float> uv;           // uv per vertex (empty if absent)
    std::vector<uint32_t> idx;       // triangle list (3 per triangle)
    int material = -1;
};
struct Mesh { std::string name; std::vector<Primitive> prims; };
struct Node { std::string name; int mesh = -1; float local[16]; std::vector<int> children; };   // column-major
struct Material {
    std::string name;
    int baseColorTexture = -1;       // index into Model::textureImage
    float baseColor[4] = {1, 1, 1, 1};
    bool doubleSided = false;
    int alphaMode = 0;               // 0 opaque, 1 mask, 2 blend
    float alphaCutoff = 0.5f;
};
struct Image { std::string name, uri, mime; std::vector<uint8_t> data; };   // data: encoded bytes (PNG/JPEG/...), may be empty for uri

class Model {
public:
    bool load(const std::string& path, std::string* err = nullptr, const FileReader& rd = FileReader());
    bool loadFromMemory(const std::vector<uint8_t>& data, const std::string& basePath, std::string* err = nullptr,
                        const FileReader& rd = FileReader());
    std::vector<Mesh> meshes;
    std::vector<Node> nodes;
    std::vector<Material> materials;
    std::vector<Image> images;
    std::vector<int> textureImage;   // texture index -> image index (-1 if none)
    std::vector<int> roots;          // root nodes of the default scene
    // Calls fn for every mesh primitive instance with its world matrix (column-major 4x4).
    void forEachPrimitive(const std::function<void(const Primitive&, const float* world)>& fn) const;
};

} // namespace glb
