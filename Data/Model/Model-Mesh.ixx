export module GW2Viewer.Data.Model:Mesh;
import :Common;
import :Texture;

export namespace GW2Viewer::Data::Model
{
struct FVFInfo;

struct Mesh : SceneObject
{
    explicit Mesh(Scene* scene, std::string_view name) : SceneObject(scene, name) { }

    void Render() override;
    void Debug() override;

    void LoadMesh(uint32 fvf, uint32 vertexCount, byte const* vertices, uint32 indexCount, byte const* indices, Texture const& textureDiffuse, Texture const& textureNormal, Token64 materialToken);
    void Finalize();

    auto& GetVertices() { return m_vertices; }
    auto& GetIndices() { return m_indices; }

    void SetBones(std::vector<Bone const*>&& bones);
    void SetRigidTransform(bool value) { m_rigidTransform = value; }
    void SetColorShifts(std::span<Matrix const> colorShifts, Texture mask = { });

    BoundingBox GetBoundingBox() const override;
    bool HitTest(HitTestContext& context) const override;

private:
    FVFInfo const* m_fvf = nullptr;
    std::vector<byte> m_vertexData;
    std::vector<Vertex> m_vertices;
    std::vector<uint16> m_indices;
    BoundingBox m_boundingBox;
    Texture m_textureDiffuse;
    Texture m_textureNormal;
    Token64 m_materialToken;
    bool m_debugHighlightHovered = false;
    bool m_rigidTransform = true;
    std::vector<Bone const*> m_bones;
    std::vector<Matrix> m_colorShifts;
    Texture m_colorShiftMasks;

    Graphics::Buffer m_vertexBuffer;
    Graphics::Buffer m_indexBuffer;
    Graphics::Buffer m_constantBuffer;
};

}
