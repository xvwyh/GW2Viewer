module GW2Viewer.Data.Model;
import :Camera;
import :Grid;
import :Material;
import :Mesh;
import :Scene;
import :Skeleton;
import GW2Viewer.Common.Time;
#include "Macros.h"

namespace GW2Viewer::Data::Model
{

Scene::Scene(Scene* scene, std::string_view name) : SceneObject(scene, name)
{
    m_backgroundColor = { 0.1f, 0.1f, 0.15f, 1.0f };
    m_lightDirection = { std::cos(DirectX::XM_PIDIV4), std::sin(DirectX::XM_PIDIV4), 1.0f };
    m_lightAutoRotate = false;
    (m_basicMaterial = std::make_unique<Material>(this))->CreateBasic();
    (m_debugShapesMaterial = std::make_unique<Material>(this))->CreateDebugShapes();

    D3D11_TEXTURE2D_DESC const desc
    {
        .Width = 1, .Height = 1, .MipLevels = 1, .ArraySize = 1,
        .Format = DXGI_FORMAT_R8G8B8A8_UNORM, .SampleDesc = { 1, 0 },
        .Usage = D3D11_USAGE_IMMUTABLE, .BindFlags = D3D11_BIND_SHADER_RESOURCE
    };
    uint32 const blackPixel = 0x00000000;
    D3D11_SUBRESOURCE_DATA data { &blackPixel, sizeof(blackPixel), 0 };
    ComPtr<ID3D11Texture2D> tex;
    auto const device = G::Services::Graphics.Device;
    device->CreateTexture2D(&desc, &data, &tex);
    device->CreateShaderResourceView(tex.Get(), nullptr, &m_dummyTextureBlack);

    uint32 const whitePixel = 0xFFFFFFFF;
    data = { &whitePixel, sizeof(whitePixel), 0 };
    device->CreateTexture2D(&desc, &data, &tex);
    device->CreateShaderResourceView(tex.Get(), nullptr, &m_dummyTextureWhite);

    uint32 const flatNormal = 0xFFFF8080;
    data.pSysMem = &flatNormal;
    device->CreateTexture2D(&desc, &data, &tex);
    device->CreateShaderResourceView(tex.Get(), nullptr, &m_dummyTextureNormal);
}

Scene::~Scene() = default;

void Scene::Update()
{
    if (m_lightAutoRotate)
    {
        auto yaw = std::atan2(m_lightDirection.y, m_lightDirection.x);
        yaw += Time::DeltaSecs;
        m_lightDirection.x = std::cos(yaw);
        m_lightDirection.y = std::sin(yaw);
    }

    for (auto const& object : m_objects)
        object->Update();
}

void Scene::Render()
{
    SetCurrentMaterial(m_basicMaterial.get());
    for (auto const& object : m_objects)
        object->Render();
}

void Scene::Debug()
{
    if (scoped::CollapsingHeader("Light"))
    {
        I::SetNextItemWidth(50);
        if (auto yaw = std::atan2(m_lightDirection.y, m_lightDirection.x); I::DragFloat("Yaw", &yaw, 0.01f))
        {
            m_lightDirection.x = std::cos(yaw);
            m_lightDirection.y = std::sin(yaw);
        }
        I::SameLine();
        I::Checkbox("Auto Rotate", &m_lightAutoRotate);
        I::SetNextItemWidth(50);
        I::DragFloat("Vertical", &m_lightDirection.z, 0.01f);
        I::ColorEdit4("Background", &m_backgroundColor.x, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf);
    }

    if (scoped::CollapsingHeader("Material"))
        m_basicMaterial->Debug();

    auto first = true;
    for (auto const& object : m_objects)
    {
        if (dynamic_cast<Camera*>(object.get()))
        {
            if (scoped::CollapsingHeader(std::format("Camera {}", object->GetName()).c_str()))
                object->Debug();
        }
        else if (dynamic_cast<Grid*>(object.get()))
        {
            if (scoped::CollapsingHeader(std::format("Grid {}", object->GetName()).c_str()))
                object->Debug();
        }
        else if (dynamic_cast<Skeleton*>(object.get()))
        {
            if (scoped::CollapsingHeader(std::format("Skeleton {}", object->GetName()).c_str()))
                object->Debug();
        }
        else
        {
            if (std::exchange(first, false))
            {
                if (!I::CollapsingHeader("Objects", ImGuiTreeNodeFlags_DefaultOpen))
                    return;

                if (!I::BeginTable("ObjectsTable", 2, ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_ScrollY, { -FLT_MIN, -FLT_MIN }))
                    return;
                I::TableSetupColumn("##Fold", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoReorder | ImGuiTableColumnFlags_NoResize, I::GetFrameHeight());
                I::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch);
            }

            object->Debug();
        }
    }
    if (!first)
        I::EndTable();
}

Camera& Scene::CreateCameraOrbit(std::string_view name) { return Create<OrbitCamera>(name); }
Grid& Scene::CreateGrid(std::string_view name) { return Create<Grid>(name); }
Mesh& Scene::CreateMesh(std::string_view name) { return Create<Mesh>(name); }
Scene& Scene::CreateScene(std::string_view name) { return Create<Scene>(name); }
Skeleton& Scene::CreateSkeleton(std::string_view name) { return Create<Skeleton>(name); }

BoundingBox Scene::GetBoundingBox() const
{
    std::optional<BoundingBox> box;
    for (auto const& object : m_objects)
    {
        if (auto const mesh = dynamic_cast<Mesh*>(object.get()))
        {
            if (box)
                BoundingBox::CreateMerged(*box, *box, mesh->GetBoundingBox());
            else
                box = mesh->GetBoundingBox();
        }
    }

    return box.value_or({ Vector3::Zero, { 20, 20, 0 } });
}

bool Scene::HitTest(HitTestContext& context) const
{
    for (auto const& object : m_objects)
        object->HitTest(context);

    return context.Coarse.ClosestObject;
}

void Scene::SetCurrentMaterial(Material* material)
{
    m_currentMaterial = material;
    if (!m_debugMaterialBackup)
        m_currentMaterial->Bind();
}

void Scene::SetDebugShapes(bool enabled)
{
    if (enabled)
    {
        if (!m_debugShapesDepth++)
        {
            auto const backup = m_currentMaterial;
            SetCurrentMaterial(m_debugShapesMaterial.get());
            m_debugMaterialBackup = backup;
        }
    }
    else
    {
        if (!m_debugShapesDepth)
            std::terminate();
        if (!--m_debugShapesDepth)
            SetCurrentMaterial(std::exchange(m_debugMaterialBackup, nullptr));
    }
}

}
