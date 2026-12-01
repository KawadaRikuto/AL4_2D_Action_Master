#pragma once

#include "AABB.h"
#include "KamataEngine.h"

class Enemy;
class MapChipField;

class Player {
public:
void Initialize(KamataEngine::Model* model, KamataEngine::Camera* camera,
                const KamataEngine::Vector3& position);
void Update();
void Draw();

void SetMapChipField(MapChipField* field) { mapChipField_ = field; }
const KamataEngine::WorldTransform& GetWorldTransform() const { return worldTransform_; }
KamataEngine::Vector3 GetWorldPosition();
KamataEngine::Vector3 GetVelocity() const { return velocity_; }
KamataEngine::Vector3 GetFacing() const { return facing_; }
AABB GetAABB();
void OnCollision(const Enemy* enemy);

private:
bool CanOccupy(const KamataEngine::Vector3& position) const;

KamataEngine::WorldTransform worldTransform_;
KamataEngine::Model* model_ = nullptr;
KamataEngine::Camera* camera_ = nullptr;
MapChipField* mapChipField_ = nullptr;
KamataEngine::Vector3 velocity_{};
KamataEngine::Vector3 facing_{0.0f, 0.0f, 1.0f};
static constexpr float kHalfWidth = 0.4f;
static constexpr float kHalfHeight = 0.4f;
static constexpr float kMoveSpeed = 0.16f;
};
