#include "GameScene.h"

#include <cmath>
#include <numbers>

namespace {

constexpr float kMinSpawnDistance = 4.0f;
constexpr float kMinEnemySpacing = 1.2f;

bool IsCollision(const AABB& a, const AABB& b) { return a.min.x <= b.max.x && a.max.x >= b.min.x && a.min.y <= b.max.y && a.max.y >= b.min.y && a.min.z <= b.max.z && a.max.z >= b.min.z; }

float DistanceSquaredXZ(const KamataEngine::Vector3& a, const KamataEngine::Vector3& b) {
	const float dx = a.x - b.x;
	const float dz = a.z - b.z;
	return dx * dx + dz * dz;
}

KamataEngine::Vector3 TransformToNdc(const KamataEngine::Vector3& position, const KamataEngine::Matrix4x4& viewProjection, float w) {
	const auto& m = viewProjection.m;

	return {
	    (position.x * m[0][0] + position.y * m[1][0] + position.z * m[2][0] + m[3][0]) / w,
	    (position.x * m[0][1] + position.y * m[1][1] + position.z * m[2][1] + m[3][1]) / w,
	    (position.x * m[0][2] + position.y * m[1][2] + position.z * m[2][2] + m[3][2]) / w,
	};
}

bool IsInsideScreen(const KamataEngine::Vector3& position, const KamataEngine::Matrix4x4& viewProjection, float screenLimit = 1.0f) {
	const auto& m = viewProjection.m;
	const float w = position.x * m[0][3] + position.y * m[1][3] + position.z * m[2][3] + m[3][3];

	if (w <= 0.000001f) {
		return false;
	}

	const KamataEngine::Vector3 ndc = TransformToNdc(position, viewProjection, w);

	return ndc.x >= -screenLimit && ndc.x <= screenLimit && ndc.y >= -screenLimit && ndc.y <= screenLimit && ndc.z >= 0.0f && ndc.z <= 1.0f;
}

} // namespace

KamataEngine::Matrix4x4 Multiply(const KamataEngine::Matrix4x4& m1, const KamataEngine::Matrix4x4& m2) {
	KamataEngine::Matrix4x4 result{};

	for (int row = 0; row < 4; ++row) {
		for (int column = 0; column < 4; ++column) {
			for (int i = 0; i < 4; ++i) {
				result.m[row][column] += m1.m[row][i] * m2.m[i][column];
			}
		}
	}

	return result;
}

KamataEngine::Matrix4x4 MakeScaleMatrix(const KamataEngine::Vector3& scale) {
	KamataEngine::Matrix4x4 result{};
	result.m[0][0] = scale.x;
	result.m[1][1] = scale.y;
	result.m[2][2] = scale.z;
	result.m[3][3] = 1.0f;
	return result;
}

KamataEngine::Matrix4x4 MakeRotateXMatrix(float radian) {
	KamataEngine::Matrix4x4 result{};
	result.m[0][0] = 1.0f;
	result.m[1][1] = std::cos(radian);
	result.m[1][2] = std::sin(radian);
	result.m[2][1] = -std::sin(radian);
	result.m[2][2] = std::cos(radian);
	result.m[3][3] = 1.0f;
	return result;
}

KamataEngine::Matrix4x4 MakeRotateYMatrix(float radian) {
	KamataEngine::Matrix4x4 result{};
	result.m[0][0] = std::cos(radian);
	result.m[0][2] = -std::sin(radian);
	result.m[1][1] = 1.0f;
	result.m[2][0] = std::sin(radian);
	result.m[2][2] = std::cos(radian);
	result.m[3][3] = 1.0f;
	return result;
}

KamataEngine::Matrix4x4 MakeRotateZMatrix(float radian) {
	KamataEngine::Matrix4x4 result{};
	result.m[0][0] = std::cos(radian);
	result.m[0][1] = std::sin(radian);
	result.m[1][0] = -std::sin(radian);
	result.m[1][1] = std::cos(radian);
	result.m[2][2] = 1.0f;
	result.m[3][3] = 1.0f;
	return result;
}

KamataEngine::Matrix4x4 MakeTranslateMatrix(const KamataEngine::Vector3& translation) {
	KamataEngine::Matrix4x4 result{};
	result.m[0][0] = 1.0f;
	result.m[1][1] = 1.0f;
	result.m[2][2] = 1.0f;
	result.m[3][0] = translation.x;
	result.m[3][1] = translation.y;
	result.m[3][2] = translation.z;
	result.m[3][3] = 1.0f;
	return result;
}

KamataEngine::Matrix4x4 MakeAffineMatrix(const KamataEngine::Vector3& scale, const KamataEngine::Vector3& rotation, const KamataEngine::Vector3& translation) {
	const KamataEngine::Matrix4x4 scaleMatrix = MakeScaleMatrix(scale);
	const KamataEngine::Matrix4x4 rotateX = MakeRotateXMatrix(rotation.x);
	const KamataEngine::Matrix4x4 rotateY = MakeRotateYMatrix(rotation.y);
	const KamataEngine::Matrix4x4 rotateZ = MakeRotateZMatrix(rotation.z);
	const KamataEngine::Matrix4x4 rotate = Multiply(rotateX, Multiply(rotateY, rotateZ));

	return Multiply(Multiply(scaleMatrix, rotate), MakeTranslateMatrix(translation));
}

void UpdateWorldTransform(KamataEngine::WorldTransform& worldTransform) {
	worldTransform.matWorld_ = MakeAffineMatrix(worldTransform.scale_, worldTransform.rotation_, worldTransform.translation_);
	worldTransform.TransferMatrix();
}

void GameScene::Initialize() {
	mapChipField_ = new MapChipField();
	mapChipField_->LoadMapChipCsv("Resources/blocks.csv");

	model_ = KamataEngine::Model::CreateFromOBJ("player", true);
	modelBlock_ = KamataEngine::Model::CreateFromOBJ("block", true);
	modelSkydome_ = KamataEngine::Model::CreateFromOBJ("skydome", true);
	modelEnemy_ = KamataEngine::Model::CreateFromOBJ("enemy", true);
	modelDeathParticle_ = KamataEngine::Model::CreateFromOBJ("deathParticle", true);

	camera_.farZ = 1000.0f;
	camera_.Initialize();

	debugCamera_ = new KamataEngine::DebugCamera(KamataEngine::WinApp::kWindowWidth, KamataEngine::WinApp::kWindowHeight);
	debugCamera_->SetFarZ(1000.0f);

	player_ = new Player();
	const KamataEngine::Vector3 playerPosition = mapChipField_->GetMapChipPositionByIndex(10, 16);

	player_->Initialize(model_, &camera_, playerPosition);
	player_->SetMapChipField(mapChipField_);

	// プレイヤーがジャンプしても、敵は既存の出現高さに配置する。
	enemySpawnY_ = mapChipField_->GetMapChipPositionByIndex(10, 18).y;

	SpawnEnemy({playerPosition.x + 13.0f, enemySpawnY_, playerPosition.z + 8.0f}, Enemy::DetectionMode::kRadius);
	SpawnEnemy({playerPosition.x - 5.0f, enemySpawnY_, playerPosition.z + 2.0f}, Enemy::DetectionMode::kFieldOfView);
	SpawnEnemy({playerPosition.x + 2.0f, enemySpawnY_, playerPosition.z - 7.0f}, Enemy::DetectionMode::kAlwaysChase);

	deathParticles_ = new DeathParticles();
	deathParticles_->Initialize(modelDeathParticle_, &camera_, playerPosition);

	spawnWarningTransform_.Initialize();
	spawnWarningColor_.Initialize();
	spawnWarningColor_.SetColor({0.2f, 0.85f, 1.0f, 1.0f});

	cameraController_ = new CameraController();
	cameraController_->Initialize();
	cameraController_->SetTarget(player_);
	cameraController_->Reset();

	camera_.matView = cameraController_->GetCamera().matView;
	camera_.matProjection = cameraController_->GetCamera().matProjection;
	camera_.TransferMatrix();
	viewProjection_ = Multiply(camera_.matView, camera_.matProjection);

	skydome_ = new Skydome();
	skydome_->Initialize(modelSkydome_, &camera_);

	GenerateBlocks();
}

void GameScene::SpawnEnemy(const KamataEngine::Vector3& position, Enemy::DetectionMode detectionMode) {
	Enemy* enemy = new Enemy();
	enemy->Initialize(modelEnemy_, &camera_, position);
	enemy->SetTarget(player_, detectionMode);
	enemies_.push_back(enemy);
}

std::optional<KamataEngine::Vector3> GameScene::FindSpawnPosition(const KamataEngine::Vector3& playerPosition, const KamataEngine::Matrix4x4& viewProjection, bool spawnInsideScreen) {
	constexpr int kMaxAttempts = 32;
	constexpr float kTwoPi = 2.0f * std::numbers::pi_v<float>;

	std::uniform_real_distribution<float> angleDistribution{0.0f, kTwoPi};
	std::uniform_real_distribution<float> radiusDistribution{
	    spawnInsideScreen ? kMinSpawnDistance : 20.0f,
	    spawnInsideScreen ? 9.0f : 40.0f,
	};

	// 画面内は端から少し離し、画面外は端を少し越えた候補を使う。
	const float screenLimit = spawnInsideScreen ? 0.9f : 1.1f;

	for (int attempt = 0; attempt < kMaxAttempts; ++attempt) {
		const float angle = angleDistribution(randomEngine_);
		const float radius = radiusDistribution(randomEngine_);
		const KamataEngine::Vector3 candidate = {
		    playerPosition.x + std::cos(angle) * radius,
		    enemySpawnY_,
		    playerPosition.z + std::sin(angle) * radius,
		};

		if (IsInsideScreen(candidate, viewProjection, screenLimit) != spawnInsideScreen) {
			continue;
		}

		bool tooCloseToEnemy = false;
		for (Enemy* enemy : enemies_) {
			if (enemy && DistanceSquaredXZ(candidate, enemy->GetWorldPosition()) < kMinEnemySpacing * kMinEnemySpacing) {
				tooCloseToEnemy = true;
				break;
			}
		}

		if (!tooCloseToEnemy) {
			return candidate;
		}
	}

	return std::nullopt;
}

void GameScene::UpdateEnemySpawning(const KamataEngine::Matrix4x4& viewProjection) {
	const KamataEngine::Vector3& playerPosition = player_->GetWorldTransform().translation_;

	if (pendingSpawnPosition_) {
		--spawnWarningFrames_;

		if (spawnWarningFrames_ == 0) {
			const KamataEngine::Vector3 position = *pendingSpawnPosition_;
			pendingSpawnPosition_.reset();

			// 予兆中にプレイヤーが近づいたときは今回の出現を見送る。
			if (enemies_.size() < kMaxEnemies && DistanceSquaredXZ(position, playerPosition) >= kMinSpawnDistance * kMinSpawnDistance) {
				SpawnEnemy(position, Enemy::DetectionMode::kAlwaysChase);
			}
		} else {
			const float progress = 1.0f - static_cast<float>(spawnWarningFrames_) / static_cast<float>(kSpawnWarningFrames);
			const float pulse = 0.9f + 0.3f * std::sin(progress * 6.0f * std::numbers::pi_v<float>);

			spawnWarningTransform_.scale_ = {pulse, 0.12f, pulse};
			UpdateWorldTransform(spawnWarningTransform_);
		}
	}

	if (enemies_.size() >= kMaxEnemies) {
		return;
	}

	if (--spawnIntervalFrames_ > 0) {
		return;
	}

	spawnIntervalFrames_ = kSpawnIntervalFrames;
	const bool spawnInsideScreen = spawnInsideNext_;
	spawnInsideNext_ = !spawnInsideNext_;

	const auto position = FindSpawnPosition(playerPosition, viewProjection, spawnInsideScreen);

	if (!position) {
		return;
	}

	if (spawnInsideScreen) {
		pendingSpawnPosition_ = *position;
		spawnWarningFrames_ = kSpawnWarningFrames;

		spawnWarningTransform_.translation_ = *position;
		spawnWarningTransform_.scale_ = {0.9f, 0.12f, 0.9f};
		UpdateWorldTransform(spawnWarningTransform_);
	} else {
		SpawnEnemy(*position, Enemy::DetectionMode::kAlwaysChase);
	}
}

void GameScene::GenerateBlocks() {
	worldTransformBlocks_.resize(MapChipField::kNumBlockVertical);

	for (auto& blockLine : worldTransformBlocks_) {
		blockLine.resize(MapChipField::kNumBlockHorizontal);
	}

	for (uint32_t i = 0; i < MapChipField::kNumBlockVertical; ++i) {
		for (uint32_t j = 0; j < MapChipField::kNumBlockHorizontal; ++j) {
			if (mapChipField_->GetMapChipTypeByIndex(j, i) == MapChipType::kBlank) {
				continue;
			}

			auto*& block = worldTransformBlocks_[i][j];
			block = new KamataEngine::WorldTransform();
			block->Initialize();
			block->translation_ = mapChipField_->GetMapChipPositionByIndex(j, i);
		}
	}
}

void GameScene::Update() {
#ifdef _DEBUG
	if (KamataEngine::Input::GetInstance()->TriggerKey(DIK_TAB)) {
		isDebugCameraActive_ = !isDebugCameraActive_;
	}
#endif

	if (player_) {
		player_->Update();
	}

	for (Enemy* enemy : enemies_) {
		if (enemy) {
			enemy->Update();
		}
	}

	if (deathParticles_) {
		deathParticles_->Update();
	}

	if (skydome_) {
		skydome_->Update();
	}

	for (auto& blockLine : worldTransformBlocks_) {
		for (KamataEngine::WorldTransform* block : blockLine) {
			if (block) {
				UpdateWorldTransform(*block);
			}
		}
	}

	cameraController_->Update();

	if (isDebugCameraActive_) {
		debugCamera_->Update();
		camera_.matView = debugCamera_->GetCamera().matView;
		camera_.matProjection = debugCamera_->GetCamera().matProjection;
	} else {
		camera_.matView = cameraController_->GetCamera().matView;
		camera_.matProjection = cameraController_->GetCamera().matProjection;
	}

	camera_.TransferMatrix();

	// 出現候補と敵描画の両方に、今フレームのカメラ行列を使う。
	viewProjection_ = Multiply(camera_.matView, camera_.matProjection);
	UpdateEnemySpawning(viewProjection_);

	CheckAllCollisions();
}

void GameScene::CheckAllCollisions() {
	const AABB playerAabb = player_->GetAABB();

	for (Enemy* enemy : enemies_) {
		if (enemy && IsCollision(playerAabb, enemy->GetAABB())) {
			player_->OnCollision(enemy);
			enemy->OnCollision(player_);
		}
	}
}

void GameScene::Draw() {
	if (skydome_) {
		skydome_->Draw();
	}

	if (player_) {
		player_->Draw();
	}

	for (Enemy* enemy : enemies_) {
		if (enemy && IsInsideScreen(enemy->GetWorldPosition(), viewProjection_)) {
			enemy->Draw();
		}
	}

	if (deathParticles_) {
		deathParticles_->Draw();
	}

	for (auto& blockLine : worldTransformBlocks_) {
		for (KamataEngine::WorldTransform* block : blockLine) {
			if (block) {
				modelBlock_->Draw(*block, camera_);
			}
		}
	}

	if (pendingSpawnPosition_) {
		modelDeathParticle_->Draw(spawnWarningTransform_, camera_, &spawnWarningColor_);
	}
}

GameScene::~GameScene() {
	for (auto& blockLine : worldTransformBlocks_) {
		for (KamataEngine::WorldTransform* block : blockLine) {
			delete block;
		}
	}

	for (Enemy* enemy : enemies_) {
		delete enemy;
	}

	delete deathParticles_;
	delete mapChipField_;
	delete skydome_;
	delete modelSkydome_;
	delete cameraController_;
	delete debugCamera_;
	delete modelEnemy_;
	delete modelDeathParticle_;
	delete player_;
	delete model_;
	delete modelBlock_;
}