#include "CameraController.h"

#include "Player.h"
#include <cmath>
#include <numbers>

namespace {

KamataEngine::Vector3 Lerp(const KamataEngine::Vector3& start, const KamataEngine::Vector3& end, float t) {
	return {
	    start.x + (end.x - start.x) * t,
	    start.y + (end.y - start.y) * t,
	    start.z + (end.z - start.z) * t,
	};
}

} // namespace

void CameraController::Initialize() {
	camera_.farZ = 1000.0f;
	camera_.Initialize();

	// 真上では90度。斜めでは高さと手前への距離から角度を求める。
	const float pitch = kUseTopDownView ? std::numbers::pi_v<float> / 2.0f : std::atan2(targetOffset_.y, -targetOffset_.z);

	camera_.rotation_ = {pitch, 0.0f, 0.0f};
	camera_.UpdateMatrix();
}

void CameraController::Reset() {
	if (!target_) {
		return;
	}

	const KamataEngine::Vector3& position = target_->GetWorldTransform().translation_;

	// 開始時は補間せず、スポーン位置に合わせる。
	destination_ = {
	    position.x + targetOffset_.x,
	    position.y + targetOffset_.y,
	    position.z + targetOffset_.z,
	};

	camera_.translation_ = destination_;
	camera_.UpdateMatrix();
}

void CameraController::Update() {
	if (!target_) {
		return;
	}

	const KamataEngine::Vector3& position = target_->GetWorldTransform().translation_;

	// XZ平面を追従する。YはResetで設定した高さを使う。
	destination_.x = position.x + targetOffset_.x;
	destination_.z = position.z + targetOffset_.z;

	camera_.translation_ = Lerp(camera_.translation_, destination_, kInterpolationRate);
	camera_.UpdateMatrix();
}