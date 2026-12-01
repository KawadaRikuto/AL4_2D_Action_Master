#pragma once

#include "CameraController.h"
#include "DeathParticles.h"
#include "Enemy.h"
#include "KamataEngine.h"
#include "MapChipField.h"
#include "Player.h"
#include "Skydome.h"
#include "WorldTransformUpdate.h"

#include <3d/DebugCamera.h>

#include <cstddef>
#include <cstdint>
#include <list>
#include <memory>
#include <optional>
#include <random>
#include <vector>

class GameScene {
public:
	~GameScene();

	void Initialize();
	void Update();
	void Draw();
	void DrawScoreUI();

private:
	struct ScoreItem {
		KamataEngine::WorldTransform transform;
		float speed = 0.0f;
		bool attracting = false;
	};

	struct ScoreFlight {
		std::unique_ptr<KamataEngine::Sprite> sprite;
		KamataEngine::Vector2 position{};
		float angle = 0.0f;
		float age = 0.0f;
	};

	void GenerateBlocks();
	void CheckAllCollisions();
	void UpdateWallAttack();
	KamataEngine::WorldTransform laserTransform_;
	KamataEngine::WorldTransform shotTransform_;
	KamataEngine::ObjectColor attackColor_;
KamataEngine::Vector3 shotVelocity_{};
KamataEngine::WorldTransform floorTransform_;
KamataEngine::ObjectColor floorColor_;
KamataEngine::ObjectColor slowColor_;
	int laserFrames_ = 0;
	int shotFrames_ = 0;

	void UpdateEnemySpawning(const KamataEngine::Matrix4x4& viewProjection);
	std::optional<KamataEngine::Vector3> FindSpawnPosition(const KamataEngine::Vector3& playerPosition, const KamataEngine::Matrix4x4& viewProjection, bool spawnInsideScreen);
	void SpawnEnemy(const KamataEngine::Vector3& position, Enemy::DetectionMode detectionMode);

	void InitializeScoreItems(const KamataEngine::Vector3& playerStart);
	void UpdateScoreItems();
	void UpdateScoreFlights();
	void RefreshScoreDigits();

	KamataEngine::Model* model_ = nullptr;
	KamataEngine::Model* modelBlock_ = nullptr;
	KamataEngine::Model* modelSkydome_ = nullptr;
	KamataEngine::Model* modelEnemy_ = nullptr;
	KamataEngine::Model* modelDeathParticle_ = nullptr;

	KamataEngine::Camera camera_;
	CameraController* cameraController_ = nullptr;
	bool isDebugCameraActive_ = false;
	KamataEngine::DebugCamera* debugCamera_ = nullptr;

	Player* player_ = nullptr;
	std::list<Enemy*> enemies_;
	DeathParticles* deathParticles_ = nullptr;
	Skydome* skydome_ = nullptr;
	MapChipField* mapChipField_ = nullptr;
	std::vector<std::vector<KamataEngine::WorldTransform*>> worldTransformBlocks_;

	static constexpr int kSpawnIntervalFrames = 120;
	static constexpr int kSpawnWarningFrames = 45;
	static constexpr std::size_t kMaxEnemies = 24;

	std::mt19937 randomEngine_{std::random_device{}()};
	int spawnIntervalFrames_ = kSpawnIntervalFrames;
	int spawnWarningFrames_ = 0;
	bool spawnInsideNext_ = true;
	float enemySpawnY_ = 0.0f;

	std::optional<KamataEngine::Vector3> pendingSpawnPosition_;
	KamataEngine::WorldTransform spawnWarningTransform_;
	KamataEngine::ObjectColor spawnWarningColor_;
	KamataEngine::Matrix4x4 viewProjection_{};

	std::list<ScoreItem> scoreItems_;
	std::list<ScoreFlight> scoreFlights_;
	KamataEngine::ObjectColor scoreItemColor_;
	std::vector<std::unique_ptr<KamataEngine::Sprite>> scoreDigits_;
	KamataEngine::Vector2 scoreUiPosition_{};
	uint32_t scoreIconTexture_ = 0;
	uint32_t scoreDigitTexture_ = 0;
	int score_ = 0;
};
