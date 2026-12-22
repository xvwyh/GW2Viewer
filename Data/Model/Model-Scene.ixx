export module GW2Viewer.Data.Model:Scene;
import :Common;

export namespace GW2Viewer::Data::Model
{

struct Scene : SceneObject
{
    explicit Scene(Scene* scene, std::string_view name);
    ~Scene() override;

    void Update() override;
    void Render() override;
    void Debug() override;

    Camera& CreateCameraOrbit(std::string_view name);
    Grid& CreateGrid(std::string_view name);
    Mesh& CreateMesh(std::string_view name);
    Scene& CreateScene(std::string_view name);
    Skeleton& CreateSkeleton(std::string_view name);

    auto const& GetObjects() const { return m_objects; }

    BoundingBox GetBoundingBox() const override;
    bool HitTest(HitTestContext& context) const override;

    auto GetBackgroundColor() const { return m_backgroundColor; }
    auto SetBackgroundColor(ImVec4 value) { m_backgroundColor = value; }

    auto GetLightDirection() const { return m_lightDirection; }
    void SetLightDirection(Vector3 value) { m_lightDirection = value; }

    auto& GetBasicMaterial() const { return *m_basicMaterial.get(); }
    auto& GetDebugShapesMaterial() const { return *m_debugShapesMaterial.get(); }
    void SetCurrentMaterial(Material* material);
    void SetDebugShapes(bool enabled);

    auto GetDummyTextureBlack() const { return m_dummyTextureBlack.Get(); }
    auto GetDummyTextureWhite() const { return m_dummyTextureWhite.Get(); }
    auto GetDummyTextureNormal() const { return m_dummyTextureNormal.Get(); }

private:
    ImVec4 m_backgroundColor;
    Vector3 m_lightDirection;
    bool m_lightAutoRotate;

    std::unique_ptr<Material> m_basicMaterial;
    std::unique_ptr<Material> m_debugShapesMaterial;
    Material* m_currentMaterial = nullptr;
    Material* m_debugMaterialBackup = nullptr;
    uint32 m_debugShapesDepth = 0;

    std::list<std::unique_ptr<SceneObject>> m_objects;
    template<typename T, typename... TArgs> requires std::is_assignable_v<SceneObject, T>
    T& Create(std::string_view name, TArgs&&... args)
    {
        return *(T*)m_objects.emplace_back(std::make_unique<T>(this, name, std::forward<TArgs>(args)...)).get();
    }

    ComPtr<ID3D11ShaderResourceView> m_dummyTextureBlack;
    ComPtr<ID3D11ShaderResourceView> m_dummyTextureWhite;
    ComPtr<ID3D11ShaderResourceView> m_dummyTextureNormal;
};

}
