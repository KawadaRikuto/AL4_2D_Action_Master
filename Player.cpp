#include "Player.h"

#include "MapChipField.h"
#include "WorldTransformUpdate.h"

#include <cmath>

void Player::Initialize(
    KamataEngine::Model* model, KamataEngine::Camera* camera,
    const KamataEngine::Vector3& position) {
model_ = model;
camera_ = camera;
worldTransform_.Initialize();
worldTransform_.translation_ = position;
worldTransform_.rotation_ = {};
velocity_ = {};
facing_ = {0.0f, 0.0f, 1.0f};
UpdateWorldTransform(worldTransform_);
}

bool Player::CanOccupy(const KamataEngine::Vector3& position) const {
if (!mapChipField_) {
return true;
}

for (float x : {-kHalfWidth, kHalfWidth}) {
for (float z : {-kHalfWidth, kHalfWidth}) {
if (!mapChipField_->IsFlowWalkable({position.x + x, position.y, position.z + z})) {
return false;
}
}
}
return true;
}

void Player::Update() {
auto* input = KamataEngine::Input::GetInstance();
const bool left = input->PushKey(DIK_A) || input->PushKey(DIK_LEFT);
const bool right = input->PushKey(DIK_D) || input->PushKey(DIK_RIGHT);
const bool forward = input->PushKey(DIK_W) || input->PushKey(DIK_UP);
const bool back = input->PushKey(DIK_S) || input->PushKey(DIK_DOWN);

const float x = static_cast<float>(right) - static_cast<float>(left);
const float z = static_cast<float>(forward) - static_cast<float>(back);
const float length = std::hypot(x, z);
auto& position = worldTransform_.translation_;
const auto previous = position;

if (length > 0.0f) {
facing_ = {x / length, 0.0f, z / length};
worldTransform_.rotation_.y = std::atan2(facing_.x, facing_.z);

auto candidate = position;
candidate.x += facing_.x * kMoveSpeed;
if (CanOccupy(candidate)) {
position = candidate;
}

candidate = position;
candidate.z += facing_.z * kMoveSpeed;
if (CanOccupy(candidate)) {
position = candidate;
}
}

velocity_ = {position.x - previous.x, 0.0f, position.z - previous.z};
UpdateWorldTransform(worldTransform_);
}

void Player::Draw() {
model_->Draw(worldTransform_, *camera_);
}

KamataEngine::Vector3 Player::GetWorldPosition() {
return worldTransform_.translation_;
}

AABB Player::GetAABB() {
const auto position = GetWorldPosition();
return {
    {position.x - kHalfWidth, position.y - kHalfHeight, position.z - kHalfWidth},
    {position.x + kHalfWidth, position.y + kHalfHeight, position.z + kHalfWidth},
};
}

void Player::OnCollision(const Enemy* playerEnemy) {
(void)playerEnemy;
}
