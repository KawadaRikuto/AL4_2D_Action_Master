#pragma once
#include "KamataEngine.h"

class Player;

class CameraController {
public:
	void Initialize();
	void Update();
	void Reset();

	void SetTarget(Player* target) { target_ = target; }
	const KamataEngine::Camera& GetCamera() const { return camera_; }

private:
	// true: 真上から見下ろす / false: 斜めから見下ろす
	static constexpr bool kUseTopDownView = false;
	static constexpr float kInterpolationRate = 0.1f;

	KamataEngine::Camera camera_;
	Player* target_ = nullptr;

	KamataEngine::Vector3 targetOffset_ = kUseTopDownView ? KamataEngine::Vector3{0.0f, 30.0f, 0.0f} : KamataEngine::Vector3{0.0f, 20.0f, -15.0f};

	KamataEngine::Vector3 destination_{};
};