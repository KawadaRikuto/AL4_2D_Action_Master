#pragma once

#include "AABB.h"
#include "KamataEngine.h"
#include <optional>

class Player;
class MapChipField;

class Enemy {
public:
	enum class DetectionMode {
		kRadius,
		kFieldOfView,
		kAlwaysChase,
	};

	void Initialize(KamataEngine::Model* model, KamataEngine::Camera* camera, const KamataEngine::Vector3& position);

	void SetTarget(const Player* target, DetectionMode detectionMode);

	void SetMapChipField(const MapChipField* field) { mapChipField_ = field; }
	void Update();
	void Draw();

	KamataEngine::Vector3 GetWorldPosition();
	AABB GetAABB();
	void OnCollision(const Player* player);

private:
	bool CanDetectPlayer(const KamataEngine::Vector2& difference, float distance) const;

	KamataEngine::WorldTransform worldTransform_;
	KamataEngine::Model* model_ = nullptr;
	KamataEngine::Camera* camera_ = nullptr;

	const MapChipField* mapChipField_ = nullptr;
	const Player* target_ = nullptr;
	DetectionMode detectionMode_ = DetectionMode::kRadius;
	bool isChasing_ = false;
	std::optional<KamataEngine::Vector3> flowWaypoint_;

	static constexpr float kWalkSpeed = 0.05f;
	static constexpr float kDetectRange = 15.0f;
	static constexpr float kFieldOfViewThreshold = 0.5f;
	static constexpr float kMinDirectionDistance = 0.0001f;

	static constexpr float kWalkMotionAngleStart = -10.0f;
	static constexpr float kWalkMotionAngleEnd = 10.0f;
	static constexpr float kWalkMotionTime = 1.0f;
	float walkTimer_ = 0.0f;

	static constexpr float kWidth = 0.8f;
	static constexpr float kHeight = 0.8f;
};
