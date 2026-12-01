#include "Enemy.h"

#include "MapChipField.h"
#include "Player.h"
#include "WorldTransformUpdate.h"

#include <cassert>
#include <cmath>
#include <numbers>

namespace {

float Lerp(float start, float end, float t) { return start + (end - start) * t; }

} // namespace

void Enemy::Initialize(KamataEngine::Model* model, KamataEngine::Camera* camera, const KamataEngine::Vector3& position) {
	assert(model);
	assert(camera);

	model_ = model;
	camera_ = camera;

	worldTransform_.Initialize();
	worldTransform_.translation_ = position;
	// モデルの正面は +Z。Y軸を -90° 回転させて -X を向く。
	worldTransform_.rotation_ = {0.0f, -std::numbers::pi_v<float> / 2.0f, 0.0f};

	target_ = nullptr;
	detectionMode_ = DetectionMode::kRadius;
	isChasing_ = false;
	walkTimer_ = 0.0f;

	UpdateWorldTransform(worldTransform_);
}

void Enemy::SetTarget(const Player* target, DetectionMode detectionMode) {
	target_ = target;
	detectionMode_ = detectionMode;
	isChasing_ = false;
}

bool Enemy::CanDetectPlayer(const KamataEngine::Vector2& difference, float distance) const {
	if (detectionMode_ == DetectionMode::kAlwaysChase) {
		return true;
	}

	if (distance > kDetectRange) {
		return false;
	}

	// 円形索敵、または同じ位置にいる場合は角度の判定を省く。
	if (detectionMode_ == DetectionMode::kRadius || distance <= kMinDirectionDistance) {
		return true;
	}

	const float yaw = worldTransform_.rotation_.y;
	const KamataEngine::Vector2 forward = {std::sin(yaw), std::cos(yaw)};
	const KamataEngine::Vector2 toPlayer = {
	    difference.x / distance,
	    difference.y / distance,
	};

	// Vector2 の x はワールドの X、y はワールドの Z に対応する。
	const float dot = forward.x * toPlayer.x + forward.y * toPlayer.y;
	return dot >= kFieldOfViewThreshold;
}

void Enemy::Update() {
	bool isWalking = false;

	if (target_) {
		const KamataEngine::Vector3& playerPosition = target_->GetWorldTransform().translation_;
		KamataEngine::Vector3& enemyPosition = worldTransform_.translation_;

		const KamataEngine::Vector2 difference = {
		    playerPosition.x - enemyPosition.x,
		    playerPosition.z - enemyPosition.z,
		};
		const float distance = std::sqrt(difference.x * difference.x + difference.y * difference.y);

		const bool canTrack = isChasing_ || CanDetectPlayer(difference, distance);
		isChasing_ = canTrack && (!mapChipField_ || !mapChipField_->RaycastBlocks(enemyPosition, playerPosition));

		// 同じ位置では正規化を避け、1フレームで目標を通り越さない。
		if (isChasing_ && distance > kMinDirectionDistance) {
			const float moveDistance = distance < kWalkSpeed ? distance : kWalkSpeed;

			enemyPosition.x += (difference.x / distance) * moveDistance;
			enemyPosition.z += (difference.y / distance) * moveDistance;

			worldTransform_.rotation_.y = std::atan2(difference.x, difference.y);
			isWalking = true;
		}
	}

	if (isWalking) {
		walkTimer_ += 1.0f / 60.0f;
		const float phase = 2.0f * std::numbers::pi_v<float> * walkTimer_ / kWalkMotionTime;
		const float t = (std::sin(phase) + 1.0f) / 2.0f;
		const float angle = Lerp(kWalkMotionAngleStart, kWalkMotionAngleEnd, t);
		worldTransform_.rotation_.x = angle * std::numbers::pi_v<float> / 180.0f;
	} else {
		walkTimer_ = 0.0f;
		worldTransform_.rotation_.x = 0.0f;
	}

	UpdateWorldTransform(worldTransform_);
}

void Enemy::Draw() { model_->Draw(worldTransform_, *camera_); }

KamataEngine::Vector3 Enemy::GetWorldPosition() {
	return {
	    worldTransform_.matWorld_.m[3][0],
	    worldTransform_.matWorld_.m[3][1],
	    worldTransform_.matWorld_.m[3][2],
	};
}

AABB Enemy::GetAABB() {
	const KamataEngine::Vector3 worldPosition = GetWorldPosition();

	AABB aabb;
	aabb.min = {
	    worldPosition.x - kWidth / 2.0f,
	    worldPosition.y - kHeight / 2.0f,
	    worldPosition.z - kWidth / 2.0f,
	};

	aabb.max = {
	    worldPosition.x + kWidth / 2.0f,
	    worldPosition.y + kHeight / 2.0f,
	    worldPosition.z + kWidth / 2.0f,
	};

	return aabb;
}

void Enemy::OnCollision(const Player* player) { (void)player; }
