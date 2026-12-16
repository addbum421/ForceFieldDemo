//
// Created by 유범익 on 26. 11. 11..
//

#include "Gaussian.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <format>
#include <fstream>
#include <limits>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace ffd
{

namespace
{

// ---- PLY header ----

enum class PlyType : uint8_t { Int8, UInt8, Int16, UInt16, Int32, UInt32, Float32, Float64 };

std::optional<PlyType> parsePlyType(std::string_view s)
{
    if (s == "char"   || s == "int8")    return PlyType::Int8;
    if (s == "uchar"  || s == "uint8")   return PlyType::UInt8;
    if (s == "short"  || s == "int16")   return PlyType::Int16;
    if (s == "ushort" || s == "uint16")  return PlyType::UInt16;
    if (s == "int"    || s == "int32")   return PlyType::Int32;
    if (s == "uint"   || s == "uint32")  return PlyType::UInt32;
    if (s == "float"  || s == "float32") return PlyType::Float32;
    if (s == "double" || s == "float64") return PlyType::Float64;
    return std::nullopt;
}

std::size_t plyTypeSize(PlyType t)
{
    switch (t)
    {
    case PlyType::Int8:    case PlyType::UInt8:   return 1;
    case PlyType::Int16:   case PlyType::UInt16:  return 2;
    case PlyType::Int32:   case PlyType::UInt32:
    case PlyType::Float32:                        return 4;
    case PlyType::Float64:                        return 8;
    }
    return 0;
}

template<typename T>
T loadUnaligned(const std::byte* p)
{
    T v;
    std::memcpy(&v, p, sizeof(T));
    return v;
}

// little-endian 호스트 가정 (loadPly 에서 확인)
float readAsFloat(PlyType t, const std::byte* p)
{
    switch (t)
    {
    case PlyType::Int8:    return static_cast<float>(loadUnaligned<int8_t>(p));
    case PlyType::UInt8:   return static_cast<float>(loadUnaligned<uint8_t>(p));
    case PlyType::Int16:   return static_cast<float>(loadUnaligned<int16_t>(p));
    case PlyType::UInt16:  return static_cast<float>(loadUnaligned<uint16_t>(p));
    case PlyType::Int32:   return static_cast<float>(loadUnaligned<int32_t>(p));
    case PlyType::UInt32:  return static_cast<float>(loadUnaligned<uint32_t>(p));
    case PlyType::Float32: return loadUnaligned<float>(p);
    case PlyType::Float64: return static_cast<float>(loadUnaligned<double>(p));
    }
    return 0.0f;
}

struct PlyProperty
{
    std::string name;
    PlyType     type   = PlyType::Float32;
    std::size_t offset = 0;   // element 레코드 안의 byte offset
};

struct PlyElement
{
    std::string              name;
    std::size_t              count   = 0;
    std::size_t              stride  = 0;      // 레코드 하나의 byte 크기 (list 가 없을 때만 유효)
    bool                     hasList = false;
    std::vector<PlyProperty> properties;

    [[nodiscard]] const PlyProperty* find(std::string_view n) const
    {
        const auto it = std::ranges::find(properties, n, &PlyProperty::name);
        return it == properties.end() ? nullptr : &*it;
    }
};

struct PlyHeader
{
    std::vector<PlyElement> elements;
};

// stream 을 body 첫 byte 위치에 남긴다
PlyHeader parsePlyHeader(std::istream& in, const std::filesystem::path& path)
{
    const auto fail = [&](std::string_view msg)
    {
        return std::runtime_error(std::format("PLY '{}': {}", path.string(), msg));
    };

    std::string line;
    const auto nextLine = [&]
    {
        if (!std::getline(in, line)) throw fail("unexpected end of header");
        if (!line.empty() && line.back() == '\r') line.pop_back();
    };

    nextLine();
    if (line != "ply") throw fail("not a PLY file");

    PlyHeader header;
    bool formatSeen = false;
    while (true)
    {
        nextLine();
        std::istringstream ss(line);
        std::string keyword;
        ss >> keyword;

        if (keyword.empty() || keyword == "comment" || keyword == "obj_info")
            continue;
        if (keyword == "end_header")
            break;

        if (keyword == "format")
        {
            std::string format, version;
            ss >> format >> version;
            if (format != "binary_little_endian")
                throw fail(std::format("unsupported format '{}' (only binary_little_endian)", format));
            formatSeen = true;
        }
        else if (keyword == "element")
        {
            PlyElement element;
            ss >> element.name >> element.count;
            if (!ss) throw fail(std::format("malformed element line '{}'", line));
            header.elements.push_back(std::move(element));
        }
        else if (keyword == "property")
        {
            if (header.elements.empty()) throw fail("property before any element");
            PlyElement& element = header.elements.back();

            std::string typeName;
            ss >> typeName;
            if (typeName == "list")
            {
                element.hasList = true;   // 가변 길이: vertex 에서는 지원하지 않음
                continue;
            }
            const auto type = parsePlyType(typeName);
            if (!type) throw fail(std::format("unknown property type '{}'", typeName));

            PlyProperty property{ .type = *type, .offset = element.stride };
            ss >> property.name;
            element.stride += plyTypeSize(*type);
            element.properties.push_back(std::move(property));
        }
        else
        {
            throw fail(std::format("unknown header keyword '{}'", keyword));
        }
    }

    if (!formatSeen) throw fail("missing format line");
    return header;
}

float sigmoid(float x) { return 1.0f / (1.0f + std::exp(-x)); }

// f_rest 개수 → SH degree (채널당 (d+1)^2 - 1 개 × 3 채널)
std::optional<uint32_t> shDegreeFromRestCount(std::size_t restCount)
{
    for (uint32_t d = 0; d <= Gaussian::kMaxShDegree; ++d)
        if (restCount == 3 * ((d + 1) * (d + 1) - 1)) return d;
    return std::nullopt;
}

} // namespace

Gaussian Gaussian::loadPly(const std::filesystem::path& path)
{
    static_assert(std::endian::native == std::endian::little, "PLY loader assumes a little-endian host");

    const auto fail = [&](std::string_view msg)
    {
        return std::runtime_error(std::format("PLY '{}': {}", path.string(), msg));
    };

    std::ifstream in(path, std::ios::binary);
    if (!in) throw fail("cannot open file");

    const PlyHeader header = parsePlyHeader(in, path);

    // vertex 앞의 element 는 건너뛴다 (고정 크기일 때만 가능)
    std::size_t skipBytes = 0;
    const PlyElement* vertex = nullptr;
    for (const PlyElement& element : header.elements)
    {
        if (element.name == "vertex") { vertex = &element; break; }
        if (element.hasList) throw fail(std::format("cannot skip list element '{}' before vertex", element.name));
        skipBytes += element.count * element.stride;
    }
    if (!vertex)          throw fail("no vertex element");
    if (vertex->hasList)  throw fail("vertex element has list properties");
    if (vertex->count == 0) throw fail("vertex element is empty");

    // ---- 필요한 property 를 출력 순서대로 모은다 ----
    // [0..2] xyz, [3..5] f_dc, [6] opacity, [7..9] scale, [10..13] rot(w,x,y,z), [14..] f_rest
    constexpr std::array<std::string_view, 14> kRequired = {
        "x", "y", "z", "f_dc_0", "f_dc_1", "f_dc_2", "opacity",
        "scale_0", "scale_1", "scale_2", "rot_0", "rot_1", "rot_2", "rot_3",
    };
    constexpr std::size_t kRestBase = kRequired.size();

    std::vector<const PlyProperty*> fields;
    for (const std::string_view name : kRequired)
    {
        const PlyProperty* p = vertex->find(name);
        if (!p) throw fail(std::format("missing vertex property '{}' (not a 3DGS PLY?)", name));
        fields.push_back(p);
    }
    std::size_t restCount = 0;
    while (const PlyProperty* p = vertex->find(std::format("f_rest_{}", restCount)))
    {
        fields.push_back(p);
        ++restCount;
    }

    const auto degree = shDegreeFromRestCount(restCount);
    if (!degree) throw fail(std::format("unsupported f_rest count {} (expected 0, 9, 24 or 45)", restCount));

    Gaussian g;
    g.shDegree_ = *degree;
    const std::size_t count       = vertex->count;
    const std::size_t coeffs      = g.shCoeffCount();
    const std::size_t restPerChan = coeffs - 1;

    g.positions_.resize(count);
    g.rotations_.resize(count);
    g.scales_.resize(count);
    g.opacities_.resize(count);
    g.sh_.resize(count * coeffs * 3);

    // ---- body 를 chunk 단위로 읽어 변환 ----
    in.seekg(static_cast<std::streamoff>(skipBytes), std::ios::cur);
    if (!in) throw fail("unexpected end of file");

    constexpr std::size_t kChunkVertices = 1 << 16;
    const std::size_t stride = vertex->stride;
    std::vector<std::byte> chunk(kChunkVertices * stride);
    std::vector<float>     values(fields.size());

    glm::vec3 lo( std::numeric_limits<float>::infinity());
    glm::vec3 hi(-std::numeric_limits<float>::infinity());

    for (std::size_t base = 0; base < count; base += kChunkVertices)
    {
        const std::size_t n     = std::min(kChunkVertices, count - base);
        const auto        bytes = static_cast<std::streamsize>(n * stride);
        in.read(reinterpret_cast<char*>(chunk.data()), bytes);
        if (in.gcount() != bytes)
            throw fail(std::format("unexpected end of file (read {} of {} vertices)", base + in.gcount() / stride, count));

        for (std::size_t j = 0; j < n; ++j)
        {
            const std::byte* record = chunk.data() + j * stride;
            for (std::size_t f = 0; f < fields.size(); ++f)
                values[f] = readAsFloat(fields[f]->type, record + fields[f]->offset);

            const std::size_t i = base + j;
            const glm::vec3 pos(values[0], values[1], values[2]);
            g.positions_[i] = pos;
            g.opacities_[i] = sigmoid(values[6]);
            g.scales_[i]    = glm::exp(glm::vec3(values[7], values[8], values[9]));

            const glm::quat q(values[10], values[11], values[12], values[13]);   // (w, x, y, z)
            const float     len = glm::length(q);
            g.rotations_[i] = len > 0.0f ? q / len : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);

            // PLY 의 f_rest 는 채널 우선 (f_rest_{c * restPerChan + k}) → 계수 우선 RGB 로 재배치
            float* sh = g.sh_.data() + i * coeffs * 3;
            sh[0] = values[3];
            sh[1] = values[4];
            sh[2] = values[5];
            for (std::size_t k = 0; k < restPerChan; ++k)
                for (std::size_t c = 0; c < 3; ++c)
                    sh[(k + 1) * 3 + c] = values[kRestBase + c * restPerChan + k];

            lo = glm::min(lo, pos);
            hi = glm::max(hi, pos);
        }
    }

    g.boundsMin_ = lo;
    g.boundsMax_ = hi;
    return g;
}

} // namespace ffd
