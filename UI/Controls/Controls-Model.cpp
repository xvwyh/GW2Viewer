module GW2Viewer.UI.Controls;
import GW2Viewer.UI.Notifications;
#include "Macros.h"

namespace GW2Viewer::UI::Controls
{

bool Model::Load(Data::Pack::PackFile const& file, LoadOptions const& options)
{
    if (file.GetFourCC() != fcc::MODL || !file.HasChunk(fcc::GEOM))
        return false;

    CreateScene();

    if (Options.Skeleton && file.HasChunk(fcc::SKEL))
    {
        auto loadSkeleton = [&](uint32 skeletonFileID, Data::Pack::Layout::Traversal::QueryChunk const& chunk)
        {
            if (auto const grannyModel = chunk["skeletonData"]["grannyModel"])
            {
                auto const skeleton = grannyModel["Skeleton"];
                auto& sceneSkeleton = SkeletonsByFileID[skeletonFileID];
                if (!sceneSkeleton)
                    sceneSkeleton = &Scene->CreateSkeleton(std::format("{} <c=#8>{}</c>", (std::string_view)grannyModel["Name"], (std::string_view)skeleton["Name"]));
                auto const bones = skeleton["Bones"];
                for (auto const& bone : bones)
                {
                    Data::Model::Bone* sceneBone = nullptr;
                    if (int32 const parentIndex = bone["ParentIndex"]; parentIndex >= 0)
                        if (auto const sceneBoneParent = sceneSkeleton->FindBoneByIndex(parentIndex))
                            sceneBone = &sceneBoneParent->CreateBone(bone.GetArrayIndex(), bone["Name"]);
                    if (!sceneBone)
                        sceneBone = &sceneSkeleton->CreateRootBone(bone.GetArrayIndex(), bone["Name"]);

                    auto const localTransform = bone["LocalTransform"];
                    sceneBone->SetPosition(localTransform["Position"]);
                    sceneBone->SetRotationQuaternion(localTransform["Orientation"]);
                    // TODO: localTransform["ScaleShear"]
                    //sceneBone->SetTransform(bone["InverseWorld4x4"]);
                    sceneBone->SaveBaseTransform();
                }
            }
        };
        if (uint32 const skeletonFileID = file.QueryChunk(fcc::SKEL)["fileReference"]; skeletonFileID && !SkeletonsByFileID.contains(skeletonFileID))
            if (auto skeletonPackFile = G::Game.Archive.GetPackFile(skeletonFileID); skeletonPackFile && skeletonPackFile->GetFourCC() == fcc::MODL)
                loadSkeleton(skeletonFileID, LoadedPackFiles.emplace_back(std::move(skeletonPackFile))->QueryChunk(fcc::SKEL));
        loadSkeleton(options.FileID, file.QueryChunk(fcc::SKEL));
    }

    enum class MaterialFlags
    {
        ComputeNormals = 0x8,
        TwoSided = 0x100,
        ComputeTangents = 0x800,
    };

    auto addMesh = [&](std::string_view name, uint32 flags, int32 materialIndex, uint32 fvf, uint32 vertexCount, byte const* vertices, uint32 indexCount, byte const* indices, Data::Pack::Layout::Traversal::FieldIterator& outMaterial) -> std::tuple<Data::Model::Mesh&, Data::Model::Skeleton*>
    {
        Token64 materialToken;
        Data::Model::Texture fileDiffuse, fileNormal, fileColorShiftsMask;
        std::vector<Matrix> colorShifts;
        if (materialIndex >= 0)
        {
            auto const permutations = file.QueryChunk(fcc::MODL)["permutations"];
            auto selectedPermutation = permutations[0];
            for (auto const permutation : permutations)
                if ((Token64)permutation["token"] == options.PermutationToken)
                    selectedPermutation = permutation;

            if (auto const material = selectedPermutation["materials"][materialIndex])
            {
                outMaterial = material;
                materialToken = material["token"];
                for (auto const texture : material["textures"])
                {
                    Token64 const blitId = texture["blitId"];
                    if ((Token64)texture["token"] == Token64("diffuse tex"))
                    {
                        fileDiffuse = (uint32)texture["filename"];
                        if (blitId)
                            if (auto const itr = options.BlitTextures.find(blitId); itr != options.BlitTextures.end())
                                fileDiffuse = options.BlitTextures.at(blitId);
                    }
                    else if ((Token64)texture["token"] == Token64("normal tex"))
                    {
                        fileNormal = (uint32)texture["filename"];
                        if (blitId)
                            if (auto const itr = options.BlitTextures.find(blitId); itr != options.BlitTextures.end())
                                fileNormal = options.BlitTextures.at(blitId);
                    }
                    else if ((Token64)texture["token"] == Token64("mask tex"))
                    {
                        fileColorShiftsMask = (uint32)texture["filename"];
                    }
                }
                for (auto const constant : material["constants"])
                    if (auto const itr = options.ColorShifts.find(constant["name"]); itr != options.ColorShifts.end())
                        colorShifts.emplace_back(itr->second);
            }
        }

        auto& sceneMesh = Scene->CreateMesh(name);
        sceneMesh.LoadMesh(fvf, vertexCount, vertices, indexCount, indices, fileDiffuse, fileNormal, materialToken);
        sceneMesh.GetProperties().Visible = !(flags & 4); // LOD
        sceneMesh.SetColorShifts(colorShifts, fileColorShiftsMask);

        Data::Model::Skeleton* sceneSkeleton = nullptr;
        if (file.HasChunk(fcc::SKEL))
        {
            if (uint32 const skeletonFileID = file.QueryChunk(fcc::SKEL)["fileReference"])
                if (auto const itr = SkeletonsByFileID.find(skeletonFileID); itr != SkeletonsByFileID.end())
                    sceneSkeleton = itr->second;
            if (!sceneSkeleton)
                if (auto const itr = SkeletonsByFileID.find(options.FileID); itr != SkeletonsByFileID.end())
                    sceneSkeleton = itr->second;
        }
        return { sceneMesh, sceneSkeleton };
    };
    auto postProcessMesh = [&](Data::Model::Mesh& sceneMesh, Data::Pack::Layout::Traversal::FieldIterator const& material)
    {
        auto& vertices = sceneMesh.GetVertices();
        auto& indices = sceneMesh.GetIndices();

        if (material && (MaterialFlags)(uint32)material["materialFlags"] & MaterialFlags::TwoSided)
        {
            auto const verticesCount = vertices.size();
            vertices.resize(verticesCount * 2);
            std::ranges::copy_n(vertices.data(), verticesCount, vertices.data() + verticesCount);
            for (auto i = verticesCount; i < verticesCount * 2; ++i)
                vertices[i].Normal = Vector3::One - vertices[i].Normal; // Invert the normals, but because they're stored in 0..1 range - we need to subtract them from 1

            auto const indicesCount = indices.size();
            indices.resize(indicesCount * 2);
            std::ranges::copy_n(indices.data(), indicesCount, indices.data() + indicesCount);
            for (auto i = indicesCount; i < indicesCount * 2; i += 3)
                std::swap(indices[i], indices[i + 2]);

            for (auto i = indicesCount; i < indicesCount * 2; ++i)
                indices[i] += verticesCount;
        }
    };

    for (auto const mesh : file.QueryChunk(fcc::GEOM)["meshes"])
    {
        auto const geometry = mesh["geometry"];
        auto const verts = geometry["verts"];
        auto const meshName = ((Token64)mesh["meshName"]).GetString();
        std::string_view materialName = mesh["materialName"];

        Data::Pack::Layout::Traversal::FieldIterator material;
        auto&& [sceneMesh, sceneSkeleton] = addMesh(!materialName.empty() ? std::format("{} <c=#8>{}</c>", meshName.data(), materialName) : meshName.data(),
            mesh["flags"],
            mesh["materialIndex"],
            verts["mesh"]["fvf"],
            verts["vertexCount"],
            verts["mesh"]["vertices[]"].GetPointer(),
            geometry["indices"]["indices[]"].GetArraySize(),
            geometry["indices"]["indices[]"].GetPointer(),
            material);

        if (sceneSkeleton)
        {
            std::vector<Data::Model::Bone const*> bones;
            bones.reserve(mesh["boneBindings[]"].GetArraySize());
            for (Token64 const token : mesh["boneBindings"])
                if (!bones.emplace_back(sceneSkeleton->FindBoneByToken(token)))
                    G::Notifications.AddTimed(5s, { .Type = Notification::Types::Error, .Text = std::format("Bone with token \"{}\" not found in the skeleton file", token.GetString().data()) });
            sceneMesh.SetBones(std::move(bones));
        }

        postProcessMesh(sceneMesh, material);
        sceneMesh.Finalize();
    }
    for (auto const cloth : file.QueryChunk(fcc::MODL)["clothData"])
    {
        Data::Pack::Layout::Traversal::FieldIterator material;
        auto&& [sceneMesh, sceneSkeleton] = addMesh(std::format(ICON_FA_SHIRT " Cloth {}", cloth.GetArrayIndex()),
            cloth["flags"],
            cloth["materialIndex"],
            cloth["mesh"]["fvf"],
            std::ranges::max(cloth["indices[]"], { }, [](Data::Pack::Layout::Traversal::FieldIterator const& itr) { return (uint16)itr; }) + 1,
            cloth["mesh"]["vertices[]"].GetPointer(),
            cloth["indices[]"].GetArraySize(),
            cloth["indices[]"].GetPointer(),
            material);

        auto const materialFlags = (MaterialFlags)(uint32)material["materialFlags"];

        auto& vertices = sceneMesh.GetVertices();
        auto& indices = sceneMesh.GetIndices();

        bool const computeNormals = materialFlags & MaterialFlags::ComputeNormals;
        bool const computeTangents = materialFlags & MaterialFlags::ComputeTangents;
        if (computeNormals || computeTangents)
        {
            for (auto& vertex : vertices)
            {
                if (computeNormals)
                    vertex.Normal = Vector3::Zero;
                if (computeTangents)
                {
                    vertex.Tangent = Vector3::Zero;
                    vertex.Bitangent = Vector3::Zero;
                }
            }
            for (uint32 i = 0; i < indices.size(); i += 3)
            {
                auto& v0 = vertices.at(indices[i + 0]);
                auto& v1 = vertices.at(indices[i + 1]);
                auto& v2 = vertices.at(indices[i + 2]);

                auto const edge1 = v1.Position - v0.Position;
                auto const edge2 = v2.Position - v0.Position;

                if (computeNormals)
                {
                    auto const normal = edge1.Cross(edge2);
                    for (auto v : { &v0, &v1, &v2 })
                        v->Normal += normal;
                }
                if (computeTangents)
                {
                    auto const deltaUV1 = v1.UV - v0.UV;
                    auto const deltaUV2 = v2.UV - v0.UV;
                    auto const det = deltaUV1.x * deltaUV2.y - deltaUV2.x * deltaUV1.y + 0.000001f;
                    auto const tangent = (edge1 * deltaUV2.y - edge2 * deltaUV1.y) / det;
                    auto const bitangent = (edge2 * deltaUV1.x - edge1 * deltaUV2.x) / det;
                    for (auto v : { &v0, &v1, &v2 })
                    {
                        v->Tangent += tangent;
                        v->Bitangent += bitangent;
                    }
                }
            }
            static auto unpack = [](byte const* data)
            {
                return (Vector3)DirectX::XMVectorSwizzle<DirectX::XM_SWIZZLE_Z, DirectX::XM_SWIZZLE_Y, DirectX::XM_SWIZZLE_X, DirectX::XM_SWIZZLE_W>(
                    DirectX::PackedVector::XMLoadUByteN4((DirectX::PackedVector::XMUBYTEN4 const*)data)
                ) * 2.0f - Vector3::One;
            };
            if (computeNormals)
            {
                for (auto const value : cloth["lockedNormals"])
                    vertices[value.GetArrayIndex()].Normal = unpack(value.GetPointer());

                for (auto const constraint : cloth["lod0Constraints"])
                {
                    if ((uint16)constraint["relationship"] != 2)
                        continue;

                    auto& vertexA = vertices.at((uint16)constraint["vertIndexA"]);
                    auto& vertexB = vertices.at((uint16)constraint["vertIndexB"]);
                    vertexA.Normal = vertexB.Normal = (vertexA.Normal + vertexB.Normal) * 0.5f;
                }

                for (auto& vertex : vertices)
                {
                    vertex.Normal.Normalize();
                    vertex.Normal = (vertex.Normal + Vector3::One) * 0.5f;
                }
            }
            if (computeTangents)
            {
                for (auto const value : cloth["lockedTanegents"])
                    vertices[value.GetArrayIndex()].Tangent = unpack(value.GetPointer());
                for (auto const value : cloth["lockedBitangents"])
                    vertices[value.GetArrayIndex()].Bitangent = unpack(value.GetPointer());
                for (auto& vertex : vertices)
                {
                    vertex.Tangent.Normalize();
                    vertex.Tangent = (vertex.Tangent + Vector3::One) * 0.5f;
                    vertex.Bitangent.Normalize();
                    vertex.Bitangent = (vertex.Bitangent + Vector3::One) * 0.5f;
                }
            }
        }

        if (sceneSkeleton)
        {
            std::vector<Data::Model::Bone const*> bones;
            bones.reserve(cloth["groupBindings[]"].GetArraySize());
            std::unordered_map<Token64, byte> boneTokenToBoneIndex;
            for (auto const groupBinding : cloth["groupBindings"])
            {
                Token64 const token = groupBinding["strippedToken"];
                boneTokenToBoneIndex.emplace(token, groupBinding.GetArrayIndex());
                if (!bones.emplace_back(sceneSkeleton->FindBoneByToken(token)))
                    G::Notifications.AddTimed(5s, { .Type = Notification::Types::Error, .Text = std::format("Bone with token \"{}\" not found in the skeleton file", token.GetString().data()) });
            }
            auto const groups = cloth["groups[]"];
            for (auto&& [index, vertex] : vertices | std::views::enumerate)
            {
                auto const group = groups[index];
                if (!group)
                    continue;

                for (auto const boneWeight : group["weights"])
                {
                    Token64 const token = boneWeight["token"];
                    if (auto const itr = boneTokenToBoneIndex.find(token); itr != boneTokenToBoneIndex.end())
                    {
                        vertex.BlendIndices[boneWeight.GetArrayIndex()] = itr->second;
                        vertex.BlendWeights[boneWeight.GetArrayIndex()] = boneWeight["weight"];
                        sceneMesh.SetRigidTransform(false);
                    }
                    else
                        G::Notifications.AddTimed(5s, { .Type = Notification::Types::Error, .Text = std::format("Bone with token \"{}\" not found in cloth group bindings", token.GetString().data()) });
                }
            }
            sceneMesh.SetBones(std::move(bones));
        }

        postProcessMesh(sceneMesh, material);
        sceneMesh.Finalize();
    }
    Viewport->GetCamera()->Focus(*Scene);
    return true;
}

}
