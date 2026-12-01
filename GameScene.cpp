#include "GameScene.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <utility>

namespace {

constexpr float kMinSpawnDistance = 4.0f;
constexpr float kMinEnemySpacing = 1.2f;
constexpr float kScoreIconSize = 24.0f;
constexpr float kScoreIconHalfSize = kScoreIconSize / 2.0f;

bool IsCollision(const AABB& a, const AABB& b) { return a.min.x <= b.max.x && a.max.x >= b.min.x && a.min.y <= b.max.y && a.max.y >= b.min.y && a.min.z <= b.max.z && a.max.z >= b.min.z; }

float DistanceSquaredXZ(const KamataEngine::Vector3& a, const KamataEngine::Vector3& b) {
	const float dx = a.x - b.x;
	const float dz = a.z - b.z;
	return dx * dx + dz * dz;
}

float CalculateClipW(const KamataEngine::Vector3& position, const KamataEngine::Matrix4x4& viewProjection) {
	const auto& m = viewProjection.m;
	return position.x * m[0][3] + position.y * m[1][3] + position.z * m[2][3] + m[3][3];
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
	const float w = CalculateClipW(position, viewProjection);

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
	const KamataEngine::Vector3 playerPosition = mapChipField_->GetMapChipPositionByIndex(24, 17);

	player_->Initialize(model_, &camera_, playerPosition);
	player_->SetMapChipField(mapChipField_);

	enemySpawnY_ = playerPosition.y;
	mapChipField_->UpdateFlowField(playerPosition);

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

floorTransform_.Initialize();
floorTransform_.translation_ = {
    (MapChipField::kNumBlockHorizontal - 1) * 0.5f,
    -0.55f,
    (MapChipField::kNumBlockVertical - 1) * 0.5f,
};
floorTransform_.scale_ = {
    static_cast<float>(MapChipField::kNumBlockHorizontal),
    0.10f,
    static_cast<float>(MapChipField::kNumBlockVertical),
};
UpdateWorldTransform(floorTransform_);
floorColor_.Initialize();
floorColor_.SetColor({0.23f, 0.39f, 0.52f, 1.0f});
slowColor_.Initialize();
slowColor_.SetColor({0.56f, 0.34f, 0.17f, 1.0f});
	laserTransform_.Initialize();
	shotTransform_.Initialize();
	attackColor_.Initialize();
	attackColor_.SetColor({0.25f, 0.9f, 1.0f, 1.0f});
	InitializeScoreItems(playerPosition);
}

void GameScene::SpawnEnemy(const KamataEngine::Vector3& position, Enemy::DetectionMode detectionMode) {
	if (!mapChipField_->IsFlowWalkable(position)) {
		return;
	}

	Enemy* enemy = new Enemy();
	enemy->Initialize(modelEnemy_, &camera_, position);
	enemy->SetTarget(player_, detectionMode);
	enemy->SetMapChipField(mapChipField_);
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

	const float screenLimit = spawnInsideScreen ? 0.9f : 1.1f;

	for (int attempt = 0; attempt < kMaxAttempts; ++attempt) {
		const float angle = angleDistribution(randomEngine_);
		const float radius = radiusDistribution(randomEngine_);
		const KamataEngine::Vector3 candidate{
		    playerPosition.x + std::cos(angle) * radius,
		    enemySpawnY_,
		    playerPosition.z + std::sin(angle) * radius,
		};

		if (!mapChipField_->IsFlowWalkable(candidate)) {
			continue;
		}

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

for (uint32_t z = 0; z < MapChipField::kNumBlockVertical; ++z) {
auto& row = worldTransformBlocks_[z];
row.resize(MapChipField::kNumBlockHorizontal);

for (uint32_t x = 0; x < MapChipField::kNumBlockHorizontal; ++x) {
const MapChipType type = mapChipField_->GetMapChipTypeByIndex(x, z);
if (type == MapChipType::kBlank) {
continue;
}

auto*& block = row[x];
block = new KamataEngine::WorldTransform();
block->Initialize();
block->translation_ = mapChipField_->GetMapChipPositionByIndex(x, z);

if (type == MapChipType::kSlow) {
block->translation_.y = -0.51f;
block->scale_ = {1.0f, 0.04f, 1.0f};
}
UpdateWorldTransform(*block);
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
		mapChipField_->UpdateFlowField(player_->GetWorldTransform().translation_);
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
	viewProjection_ = Multiply(camera_.matView, camera_.matProjection);

	UpdateEnemySpawning(viewProjection_);
	UpdateWallAttack();
	UpdateScoreFlights();
	UpdateScoreItems();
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

modelBlock_->Draw(floorTransform_, camera_, &floorColor_);

for (uint32_t z = 0; z < MapChipField::kNumBlockVertical; ++z) {
for (uint32_t x = 0; x < MapChipField::kNumBlockHorizontal; ++x) {
auto* block = worldTransformBlocks_[z][x];
if (block) {
if (mapChipField_->GetMapChipTypeByIndex(x, z) == MapChipType::kSlow) {
modelBlock_->Draw(*block, camera_, &slowColor_);
} else {
modelBlock_->Draw(*block, camera_);
}
}
}
}

	// 読み込み済みの敵モデルをアイテムの仮表示に使う。
	for (ScoreItem& item : scoreItems_) {
		modelEnemy_->Draw(item.transform, camera_, &scoreItemColor_);
	}

	if (laserFrames_ > 0) {
		modelBlock_->Draw(laserTransform_, camera_, &attackColor_);
	}
	if (shotFrames_ > 0) {
		modelBlock_->Draw(shotTransform_, camera_, &attackColor_);
	}

	if (pendingSpawnPosition_) {
		modelDeathParticle_->Draw(spawnWarningTransform_, camera_, &spawnWarningColor_);
	}
}

void GameScene::InitializeScoreItems(const KamataEngine::Vector3& playerStart) {
	using namespace KamataEngine;

	scoreItemColor_.Initialize();
	scoreItemColor_.SetColor({1.0f, 0.72f, 0.14f, 1.0f});

constexpr Vector2 offsets[] = {
    {4.0f, 3.0f}, {-6.0f, 5.0f}, {8.0f, -6.0f},
    {-10.0f, -7.0f}, {12.0f, 9.0f},
};

for (const auto& offset : offsets) {
const Vector3 position{
    playerStart.x + offset.x, playerStart.y, playerStart.z + offset.y,
};
if (!mapChipField_->IsFlowWalkable(position)) {
continue;
}

ScoreItem& item = scoreItems_.emplace_back();
item.transform.Initialize();
item.transform.translation_ = position;
item.transform.scale_ = {0.45f, 0.45f, 0.45f};
item.transform.rotation_.z = std::numbers::pi_v<float> / 4.0f;
UpdateWorldTransform(item.transform);
}

	scoreUiPosition_ = {
	    static_cast<float>(WinApp::kWindowWidth) - 100.0f,
	    36.0f,
	};

	// どちらもプロジェクトにある画像を使用する。
	scoreIconTexture_ = TextureManager::Load("enemy/enemy.png");
	scoreDigitTexture_ = TextureManager::Load("white1x1.png");

	RefreshScoreDigits();
}

void GameScene::UpdateScoreItems() {
	using namespace KamataEngine;

	constexpr float kDeltaTime = 1.0f / 60.0f;
	constexpr float kAttractRange = 8.0f;
	constexpr float kPickupRange = 1.0f;
	constexpr float kAcceleration = 30.0f;

	const Vector3& playerPosition = player_->GetWorldTransform().translation_;
	std::uniform_real_distribution<float> launchAngle{0.6f, 1.45f};

	for (auto item = scoreItems_.begin(); item != scoreItems_.end();) {
		Vector3& position = item->transform.translation_;
		const float dx = playerPosition.x - position.x;
		const float dz = playerPosition.z - position.z;
		float distance = std::hypot(dx, dz);

		item->attracting = item->attracting || distance <= kAttractRange;

		if (item->attracting && distance > kPickupRange) {
			item->speed += kAcceleration * kDeltaTime;
			const float step = (std::min)(distance, item->speed * kDeltaTime);
			position.x += dx * (step / distance);
			position.z += dz * (step / distance);
			distance -= step;
		}

		if (distance > kPickupRange) {
			item->transform.rotation_.y += 1.8f * kDeltaTime;
			UpdateWorldTransform(item->transform);
			++item;
			continue;
		}

		const float w = CalculateClipW(position, viewProjection_);
		const float width = static_cast<float>(WinApp::kWindowWidth);
		const float height = static_cast<float>(WinApp::kWindowHeight);

		// カメラ後方で取得した場合は画面中央から演出を始める。
		Vector2 screenPosition{width * 0.5f, height * 0.5f};

		if (w > 0.000001f) {
			const Vector3 ndc = TransformToNdc(position, viewProjection_, w);
			screenPosition.x = std::clamp((ndc.x + 1.0f) * 0.5f * width, 0.0f, width);
			screenPosition.y = std::clamp((1.0f - ndc.y) * 0.5f * height, 0.0f, height);
		}

		ScoreFlight& flight = scoreFlights_.emplace_back();
		flight.position = screenPosition;
		flight.angle = launchAngle(randomEngine_);
		flight.sprite.reset(Sprite::Create(scoreIconTexture_, {screenPosition.x - kScoreIconHalfSize, screenPosition.y - kScoreIconHalfSize}));
		flight.sprite->SetSize({kScoreIconSize, kScoreIconSize});

		item = scoreItems_.erase(item);
	}
}

void GameScene::UpdateScoreFlights() {
	constexpr float kDeltaTime = 1.0f / 60.0f;
	constexpr float kTurnSpeed = 6.0f;
	constexpr float kArriveRange = 12.0f;
	constexpr int kItemScore = 100;

	bool scoreChanged = false;

	for (auto flight = scoreFlights_.begin(); flight != scoreFlights_.end();) {
		const float dx = scoreUiPosition_.x - flight->position.x;
		const float dy = scoreUiPosition_.y - flight->position.y;
		const float distance = std::hypot(dx, dy);

		if (distance <= kArriveRange) {
			score_ += kItemScore;
			scoreChanged = true;
			flight = scoreFlights_.erase(flight);
			continue;
		}

		const float targetAngle = std::atan2(dy, dx);
		const float angleDifference = std::remainder(targetAngle - flight->angle, 2.0f * std::numbers::pi_v<float>);
		const float maxTurn = kTurnSpeed * kDeltaTime;
		flight->angle += std::clamp(angleDifference, -maxTurn, maxTurn);

		flight->age += kDeltaTime;
		const float speed = (std::min)(1100.0f, 220.0f + flight->age * 1000.0f);

		// スコア表示の近くでは移動量を抑える。
		const float step = (std::min)(speed * kDeltaTime, distance * 0.08f);
		flight->position.x += std::cos(flight->angle) * step;
		flight->position.y += std::sin(flight->angle) * step;
		flight->sprite->SetPosition({
		    flight->position.x - kScoreIconHalfSize,
		    flight->position.y - kScoreIconHalfSize,
		});

		++flight;
	}

	if (scoreChanged) {
		RefreshScoreDigits();
	}
}

void GameScene::RefreshScoreDigits() {
	using namespace KamataEngine;

	struct Segment {
		Vector2 offset;
		Vector2 size;
	};

	// 上、右上、右下、下、左下、左上、中央の順。
	constexpr Segment kSegments[] = {
	    {{2.0f, 0.0f},   {12.0f, 2.0f}},
        {{14.0f, 2.0f},  {2.0f, 9.0f} },
        {{14.0f, 13.0f}, {2.0f, 9.0f} },
        {{2.0f, 22.0f},  {12.0f, 2.0f}},
	    {{0.0f, 13.0f},  {2.0f, 9.0f} },
        {{0.0f, 2.0f},   {2.0f, 9.0f} },
        {{2.0f, 11.0f},  {12.0f, 2.0f}},
	};

	constexpr unsigned int kDigitMasks[] = {
	    0b0111111, // 0
	    0b0000110, // 1
	    0b1011011, // 2
	    0b1001111, // 3
	    0b1100110, // 4
	    0b1101101, // 5
	    0b1111101, // 6
	    0b0000111, // 7
	    0b1111111, // 8
	    0b1101111, // 9
	};

	scoreDigits_.clear();

	float x = scoreUiPosition_.x + 12.0f;
	const float y = scoreUiPosition_.y - 12.0f;

	for (char digit : std::to_string(score_)) {
		const unsigned int mask = kDigitMasks[digit - '0'];

		for (unsigned int index = 0; index < 7; ++index) {
			if ((mask & (1u << index)) == 0) {
				continue;
			}

			const Segment& segment = kSegments[index];
			std::unique_ptr<Sprite> sprite{Sprite::Create(scoreDigitTexture_, {x + segment.offset.x, y + segment.offset.y})};
			sprite->SetSize(segment.size);
			scoreDigits_.push_back(std::move(sprite));
		}

		x += 20.0f;
	}
}

void GameScene::DrawScoreUI() {
	for (const auto& digitSegment : scoreDigits_) {
		digitSegment->Draw();
	}

	for (const ScoreFlight& flight : scoreFlights_) {
		flight.sprite->Draw();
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

void GameScene::UpdateWallAttack() {
using namespace KamataEngine;

auto* input = Input::GetInstance();
const Vector3 start = player_->GetWorldPosition();
const Vector3 facing = player_->GetFacing();

if (laserFrames_ > 0) {
--laserFrames_;
}

if (input->TriggerKey(DIK_Z)) {
constexpr float kRange = 30.0f;
const Vector3 end{
    start.x + facing.x * kRange, start.y, start.z + facing.z * kRange,
};
const float length = kRange * mapChipField_->RaycastBlocks(start, end).value_or(1.0f);
laserFrames_ = 0;

if (length > 0.001f) {
laserTransform_.translation_ = {
    start.x + facing.x * length * 0.5f,
    start.y,
    start.z + facing.z * length * 0.5f,
};
laserTransform_.rotation_.y = std::atan2(facing.x, facing.z);
laserTransform_.scale_ = {0.06f, 0.06f, length};
UpdateWorldTransform(laserTransform_);
laserFrames_ = 8;
}
}

if (shotFrames_ > 0) {
auto& position = shotTransform_.translation_;
const Vector3 next{position.x + shotVelocity_.x, position.y, position.z + shotVelocity_.z};
--shotFrames_;

if (mapChipField_->RaycastBlocks(position, next)) {
shotFrames_ = 0;
} else {
position = next;
UpdateWorldTransform(shotTransform_);
}
}

if (input->TriggerKey(DIK_X) && !mapChipField_->RaycastBlocks(start, start)) {
shotVelocity_ = {facing.x * 1.5f, 0.0f, facing.z * 1.5f};
shotTransform_.translation_ = start;
shotTransform_.scale_ = {0.15f, 0.15f, 0.15f};
UpdateWorldTransform(shotTransform_);
shotFrames_ = 25;
}
}
