#include "GameScene.h"
#include "WorldTransformUpdate.h"

#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <iterator>
#include <queue>
#include <string>

namespace {
using V2 = KamataEngine::Vector2;
V2 Add(V2 a, V2 b) { return {a.x + b.x, a.y + b.y}; }
V2 Sub(V2 a, V2 b) { return {a.x - b.x, a.y - b.y}; }
V2 Scale(V2 v, float n) { return {v.x * n, v.y * n}; }
float Length(V2 v) { return std::hypot(v.x, v.y); }
V2 Unit(V2 v) {
	const float length = Length(v);
	return length > 0.00001f ? Scale(v, 1.0f / length) : V2{};
}
float Width() { return static_cast<float>(KamataEngine::WinApp::kWindowWidth); }
float Height() { return static_cast<float>(KamataEngine::WinApp::kWindowHeight); }
constexpr float kShotY = 0.1f;
constexpr float kPlayerScale = 1.20f;
constexpr float kPlayerRadius = 0.54f;
constexpr float kEnemyMoveRadius = 0.52f;
constexpr float kSmallEnemyScale = 1.05f;
constexpr float kShooterScale = 1.18f;
constexpr float kBossScale = 3.45f;
constexpr float kBossRadius = 1.75f;
constexpr int kFlightFrames = 36;
constexpr int kNeighbors[][2] = {
    {1,  0 },
    {-1, 0 },
    {0,  1 },
    {0,  -1}
};
} // namespace

void UpdateWorldTransform(KamataEngine::WorldTransform& t) {
	const auto s = t.scale_;
	const auto r = t.rotation_;
	const auto p = t.translation_;
	const float cx = std::cos(r.x), sx = std::sin(r.x);
	const float cy = std::cos(r.y), sy = std::sin(r.y);
	const float cz = std::cos(r.z), sz = std::sin(r.z);
	t.matWorld_ = {};
	auto& m = t.matWorld_.m;
	m[0][0] = s.x * cy * cz;
	m[0][1] = s.x * cy * sz;
	m[0][2] = -s.x * sy;
	m[1][0] = s.y * (sx * sy * cz - cx * sz);
	m[1][1] = s.y * (sx * sy * sz + cx * cz);
	m[1][2] = s.y * sx * cy;
	m[2][0] = s.z * (cx * sy * cz + sx * sz);
	m[2][1] = s.z * (cx * sy * sz - sx * cz);
	m[2][2] = s.z * cx * cy;
	m[3][0] = p.x;
	m[3][1] = p.y;
	m[3][2] = p.z;
	m[3][3] = 1;
	t.TransferMatrix();
}

void GameScene::Pose(Transform& t, Vec2 p, float y, Vec3 scale, float yaw) {
	t.translation_ = {p.x, y, p.y};
	t.scale_ = scale;
	t.rotation_ = {0, yaw, 0};
	UpdateWorldTransform(t);
}

GameScene::Tint* GameScene::Color(Paint paint) { return &colors_[static_cast<int>(paint)]; }

void GameScene::Initialize() {
	using namespace KamataEngine;
	playerModel_.reset(Model::CreateFromOBJ("player", true));
	enemyModel_.reset(Model::CreateFromOBJ("enemy", true));
	blockModel_.reset(Model::CreateFromOBJ("block", true));
	camera_.Initialize();
	camera_.rotation_ = {1.57079632679f, 0, 0};
	camera_.UpdateMatrix();

	// 縦横の両方が収まる最小限の距離を現在の投影行列から求める。
	const float cameraHeight = (std::max)((kHalfX + 0.6f) * camera_.matProjection.m[0][0], (kHalfZ + 0.6f) * camera_.matProjection.m[1][1]) + 0.65f;
	camera_.translation_ = {0, cameraHeight, 0};
	camera_.UpdateMatrix();

	for (auto* transform : {&playerTransform_, &lampTransform_, &beamTransform_}) {
		transform->Initialize();
	}
	const auto initialize = [](auto& transforms) {
		for (auto& transform : transforms) {
			transform.Initialize();
		}
	};
	initialize(doorTiles_);
	initialize(enemyTransforms_);
	initialize(friendlyTransforms_);
	initialize(hostileTransforms_);
	initialize(sampleTransforms_);

	const Vector4 palette[] = {
	    {0.07f, 0.16f, 0.24f, 1},
        {0.25f, 0.39f, 0.45f, 1},
        {0.55f, 0.93f, 1,     1},
        {1,     0.4f,  0.45f, 1},
        {0.48f, 0.91f, 0.76f, 1},
        {0.73f, 0.55f, 1,     1},
        {1,     0.86f, 0.36f, 1},
	    {0.4f,  0.94f, 1,     1},
        {1,     0.26f, 0.32f, 1},
        {1,     0.74f, 0.2f,  1},
        {1,     0.9f,  0.42f, 1},
        {0.76f, 0.23f, 0.32f, 1},
        {0.26f, 1,     0.73f, 1},
	};
	static_assert(std::size(palette) == static_cast<int>(Paint::Count));
	for (std::size_t i = 0; i < colors_.size(); ++i) {
		colors_[i].Initialize();
		colors_[i].SetColor(palette[i]);
	}
	const auto texture = TextureManager::Load("white1x1.png");
	for (auto& digit : digits_) {
		for (auto& segment : digit) {
			segment.reset(Sprite::Create(texture, {0, 0}));
		}
	}
	for (auto& sprite : flightSprites_) {
		sprite.reset(Sprite::Create(texture, {0, 0}));
		sprite->SetSize({8, 8});
		sprite->SetColor({1, 0.74f, 0.2f, 1});
	}
	// 1枚のモデルを引き伸ばさず、正方形の床タイルを並べる。
	constexpr float tileSize = 2.5f;
	constexpr int columns = 17;
	constexpr int rows = 10;
	for (int z = 0; z < rows; ++z) {
		for (int x = 0; x < columns; ++x) {
			auto& tile = floorTiles_.emplace_back();
			tile.Initialize();
			Pose(tile, {(x - (columns - 1) * 0.5f) * tileSize, (z - (rows - 1) * 0.5f) * tileSize}, -0.56f, {tileSize, 0.1f, tileSize});
		}
	}
	Pose(lampTransform_, {0, 10}, 0.35f, {0.92f, 0.92f, 0.92f});
	for (std::size_t i = 0; i < doorTiles_.size(); ++i) {
		Pose(doorTiles_[i], {static_cast<float>(i) - 1.5f, 12}, 0, {1, 1, 1});
	}
	LoadRoom(1);
}

void GameScene::LoadRoom(int number) {
	room_ = number;
	player_ = {0, -9};
	enemies_.clear();
	friendly_.clear();
	hostile_.clear();
	samples_.clear();
	doorsOpen_ = rewardPending_ = false;
	dashFrames_ = dashCooldown_ = invulnerable_ = cooldown_ = beamCooldown_ = beamFrames_ = 0;
	goal_ = -1;
	const auto now = Clock::now();
	survivalDeadline_ = now + std::chrono::seconds(60);
	nextSpawn_ = now + std::chrono::seconds(4);
	secondsLeft_ = 60;
	spawnIndex_ = bossPattern_ = 0;
	bossMovePhase_ = 0.0f;

	const float halfX = static_cast<float>(kHalfX);
	const float halfZ = static_cast<float>(kHalfZ);
	const float northHalf = (halfX - 1.5f) * 0.5f;
	walls_ = {
	    {{-halfX, 0},                {0.5f, halfZ + 0.5f}},
	    {{halfX, 0},                 {0.5f, halfZ + 0.5f}},
	    {{0, -halfZ},                {halfX + 0.5f, 0.5f}},
	    {{-2.0f - northHalf, halfZ}, {northHalf, 0.5f}   },
	    {{2.0f + northHalf, halfZ},  {northHalf, 0.5f}   },
	};

	if (number == 1) {
		walls_.push_back({
		    {0,    1    },
            {3.5f, 0.65f}
        });
		enemies_ = {
		    {{-13, 6}, false, 2, 0},
            {{-6, 7},  false, 2, 0},
            {{0, 8},   false, 2, 0},
            {{6, 7},   false, 2, 0},
            {{13, 6},  false, 2, 0}
        };
	} else if (number == 2) {
		walls_.push_back({
		    {-6, -1   },
            {3,  0.65f}
        });
		walls_.push_back({
		    {6, 3    },
            {3, 0.65f}
        });
		enemies_ = {
		    {{-12, 4}, true, 3, 45 },
            {{12, 5},  true, 3, 68 },
            {{-6, 8},  true, 3, 84 },
            {{6, 8},   true, 3, 103}
        };
	} else {
		walls_.push_back({
		    {-11,  1   },
            {0.8f, 2.6f}
        });
		walls_.push_back({
		    {11,   1   },
            {0.8f, 2.6f}
        });
		enemies_ = {
		    {{0, 5}, true, kBossHp, 76}
        };
	}
	BuildWallTiles();
	RebuildPaths();
	UpdateGeometry();
	UpdateCaption();
}

void GameScene::BuildWallTiles() {
	wallTiles_.clear();
	for (const Box& wall : walls_) {
		// 描画のタイル配置と既存の壁判定の外周を揃える。
		const float width = 2.0f * wall.half.x;
		const float depth = 2.0f * wall.half.y;
		const int columns = static_cast<int>(std::ceil(width));
		const int rows = static_cast<int>(std::ceil(depth));
		const float tileWidth = width / columns;
		const float tileDepth = depth / rows;
		for (int z = 0; z < rows; ++z) {
			for (int x = 0; x < columns; ++x) {
				auto& tile = wallTiles_.emplace_back();
				tile.Initialize();
				const Vec2 position{
				    wall.center.x - wall.half.x + (x + 0.5f) * tileWidth,
				    wall.center.y - wall.half.y + (z + 0.5f) * tileDepth,
				};
				Pose(tile, position, 0, {tileWidth, 1, tileDepth});
			}
		}
	}
}

std::optional<float> GameScene::HitBox(Vec2 from, Vec2 to, Box box) {
	from = Sub(from, box.center);
	to = Sub(to, box.center);
	float enter = 0, leave = 1;
	const auto clip = [&](float start, float end, float half) {
		const float delta = end - start;
		if (std::abs(delta) < 0.000001f) {
			return std::abs(start) <= half;
		}
		float a = (-half - start) / delta;
		float b = (half - start) / delta;
		if (a > b) {
			std::swap(a, b);
		}
		enter = (std::max)(enter, a);
		leave = (std::min)(leave, b);
		return enter <= leave;
	};
	if (clip(from.x, to.x, box.half.x) && clip(from.y, to.y, box.half.y)) {
		return enter;
	}
	return std::nullopt;
}

std::optional<float> GameScene::WallHit(Vec2 from, Vec2 to, float padding) const {
	std::optional<float> first;
	const auto check = [&](Box wall) {
		wall.half = Add(wall.half, {padding, padding});
		const auto hit = HitBox(from, to, wall);
		if (hit && (!first || *hit < *first)) {
			first = hit;
		}
	};
	for (const Box& wall : walls_) {
		check(wall);
	}
	if (!doorsOpen_) {
		check({
		    {0, 12  },
            {2, 0.5f}
        });
	}
	return first;
}

bool GameScene::CanMove(Vec2 from, Vec2 to, float radius) const { return std::abs(to.x) < kHalfX + 0.6f && to.y > -12.6f && to.y < 12.6f && !WallHit(from, to, radius); }

GameScene::Vec2 GameScene::Slide(Vec2 point, Vec2 delta, float radius) const {
	const Vec2 nextX{point.x + delta.x, point.y};
	if (CanMove(point, nextX, radius)) {
		point = nextX;
	}
	const Vec2 nextZ{point.x, point.y + delta.y};
	if (CanMove(point, nextZ, radius)) {
		point = nextZ;
	}
	return point;
}

void GameScene::UpdatePlayer() {
	auto* input = KamataEngine::Input::GetInstance();
	const bool left = input->PushKey(DIK_A) || input->PushKey(DIK_LEFT);
	const bool right = input->PushKey(DIK_D) || input->PushKey(DIK_RIGHT);
	const bool up = input->PushKey(DIK_W) || input->PushKey(DIK_UP);
	const bool down = input->PushKey(DIK_S) || input->PushKey(DIK_DOWN);
	// カメラ空間の右・上をXZ平面に投影して、画面基準で移動する。
	const auto& view = camera_.matView.m;
	const Vec2 screenRight = Unit({view[0][0], view[2][0]});
	const Vec2 screenUp = Unit({view[0][1], view[2][1]});
	const float horizontal = static_cast<float>(right) - static_cast<float>(left);
	const float vertical = static_cast<float>(up) - static_cast<float>(down);
	const Vec2 direction = Unit(Add(Scale(screenRight, horizontal), Scale(screenUp, vertical)));
	if (dashCooldown_ > 0)
		--dashCooldown_;
	if (dashFrames_ > 0)
		--dashFrames_;
	if (invulnerable_ > 0)
		--invulnerable_;
	const bool rightMouseDown = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
	const bool rightMousePressed = rightMouseDown && !wasRightMouseDown_;
	wasRightMouseDown_ = rightMouseDown;
	const bool dash = (rightMousePressed && GetActiveWindow() != nullptr) || input->TriggerKey(DIK_LSHIFT) || input->TriggerKey(DIK_RSHIFT);
	if (dash && dashCooldown_ == 0) {
		if (Length(direction) <= 0.0f) {
			UpdateAim();
		}
		dashDirection_ = Length(direction) > 0 ? direction : aim_;
		dashFrames_ = 14;
		dashCooldown_ = 41;
	}
	player_ = Slide(player_, dashFrames_ > 0 ? Scale(dashDirection_, 0.32f) : Scale(direction, 0.13f), kPlayerRadius);
}

bool GameScene::UpdateAim() {
	POINT mouse{};
	RECT client{};
	const HWND window = GetActiveWindow();
	if (!window || !GetCursorPos(&mouse) || !ScreenToClient(window, &mouse) || !GetClientRect(window, &client) || client.right <= 0 || client.bottom <= 0 || !PtInRect(&client, mouse)) {
		return false;
	}
	const float nx = 2.0f * mouse.x / client.right - 1.0f;
	const float ny = 1.0f - 2.0f * mouse.y / client.bottom;
	float vp[4][4]{};
	for (int row = 0; row < 4; ++row) {
		for (int column = 0; column < 4; ++column) {
			for (int k = 0; k < 4; ++k) {
				vp[row][column] += camera_.matView.m[row][k] * camera_.matProjection.m[k][column];
			}
		}
	}
	const float a = vp[0][0] - nx * vp[0][3];
	const float b = vp[2][0] - nx * vp[2][3];
	const float c = vp[0][1] - ny * vp[0][3];
	const float d = vp[2][1] - ny * vp[2][3];
	const float w = vp[3][3] + kShotY * vp[1][3];
	const float e = nx * w - vp[3][0] - kShotY * vp[1][0];
	const float f = ny * w - vp[3][1] - kShotY * vp[1][1];
	const float determinant = a * d - b * c;
	if (std::abs(determinant) > 0.000001f) {
		const Vec2 target{(e * d - b * f) / determinant, (a * f - e * c) / determinant};
		const Vec2 difference = Sub(target, player_);
		if (std::isfinite(target.x) && std::isfinite(target.y) && Length(difference) > 0.001f && target.x * vp[0][3] + target.y * vp[2][3] + w > 0) {
			aim_ = Unit(difference);
			return true;
		}
	}
	return false;
}

int GameScene::Cell(Vec2 position) {
	const int x = static_cast<int>(std::floor(position.x + 0.5f)) + kHalfX;
	const int z = static_cast<int>(std::floor(position.y + 0.5f)) + kHalfZ;
	return x >= 0 && x < kColumns && z >= 0 && z < kRows ? z * kColumns + x : -1;
}

GameScene::Vec2 GameScene::Center(int cell) { return {static_cast<float>(cell % kColumns - kHalfX), static_cast<float>(cell / kColumns - kHalfZ)}; }

void GameScene::RebuildPaths() {
	int goal = Cell(player_);
	if (goal >= 0 && !CanMove(Center(goal), Center(goal), kEnemyMoveRadius)) {
		goal = -1;
		for (const auto& offset : kNeighbors) {
			const int candidate = Cell(Add(player_, {static_cast<float>(offset[0]), static_cast<float>(offset[1])}));
			if (candidate >= 0 && CanMove(player_, Center(candidate), kEnemyMoveRadius)) {
				goal = candidate;
				break;
			}
		}
	}
	if (goal == goal_)
		return;
	goal_ = goal;
	paths_.fill(kUnreachable);
	if (goal < 0)
		return;
	std::queue<int> open;
	paths_[goal] = 0;
	open.push(goal);
	while (!open.empty()) {
		const int cell = open.front();
		open.pop();
		const Vec2 from = Center(cell);
		for (const auto& offset : kNeighbors) {
			const Vec2 to = Add(from, {static_cast<float>(offset[0]), static_cast<float>(offset[1])});
			const int next = Cell(to);
			if (next >= 0 && paths_[next] == kUnreachable && CanMove(from, to, kEnemyMoveRadius)) {
				paths_[next] = paths_[cell] + 1;
				open.push(next);
			}
		}
	}
}

void GameScene::MoveEnemy(Enemy& enemy) {
	Vec2 target = player_;
	if (CanMove(enemy.position, target, kEnemyMoveRadius)) {
		enemy.waypoint = -1;
	} else {
		if (enemy.waypoint < 0) {
			const int cell = Cell(enemy.position);
			if (cell < 0)
				return;
			int best = cell;
			const Vec2 center = Center(cell);
			for (const auto& offset : kNeighbors) {
				const int candidate = Cell(Add(center, {static_cast<float>(offset[0]), static_cast<float>(offset[1])}));
				if (candidate >= 0 && paths_[candidate] < paths_[best] && CanMove(enemy.position, Center(candidate), kEnemyMoveRadius)) {
					best = candidate;
				}
			}
			if (best == cell && (Length(Sub(center, enemy.position)) < 0.01f || !CanMove(enemy.position, center, kEnemyMoveRadius)))
				return;
			enemy.waypoint = best;
		}
		target = Center(enemy.waypoint);
	}
	const Vec2 diff = Sub(target, enemy.position);
	const float distance = Length(diff);
	const float step = (std::min)(distance, enemy.shooter ? 0.035f : 0.047f);
	const Vec2 next = Add(enemy.position, Scale(Unit(diff), step));
	if (CanMove(enemy.position, next, kEnemyMoveRadius)) {
		enemy.position = next;
		if (distance > 0.00001f)
			enemy.yaw = std::atan2(diff.x, diff.y);
	} else {
		enemy.waypoint = -1;
	}
	if (distance <= step)
		enemy.waypoint = -1;
}

void GameScene::HitPlayer() {
	if (invulnerable_ == 0 && dashFrames_ <= 6 && hp_ > 0) {
		--hp_;
		invulnerable_ = 52;
	}
}

float GameScene::EnemyRadius() const { return room_ == 3 ? kBossRadius : kEnemyMoveRadius; }

void GameScene::UpdateSurvival(Clock::time_point now) {
	const int seconds = static_cast<int>(std::chrono::ceil<std::chrono::seconds>(survivalDeadline_ - now).count());
	if (seconds != secondsLeft_) {
		secondsLeft_ = (std::max)(0, seconds);
		UpdateCaption();
	}
	if (secondsLeft_ == 0 || now < nextSpawn_) {
		return;
	}

	const bool late = secondsLeft_ <= 25;
	nextSpawn_ = now + std::chrono::milliseconds(room_ == 1 ? (late ? 1400 : 2100) : (late ? 1750 : 2500));
	constexpr Vec2 entrances[] = {
	    {-18, 7  },
        {18,  6  },
        {-16, -8 },
        {16,  -8 },
        {-8,  10 },
        {8,   10 },
        {-18, 0  },
        {18,  0  },
        {-10, -10},
        {10,  -10},
        {0,   10 },
        {0,   -10},
	};
	int remaining = late ? 4 : 3;
	const std::size_t limit = room_ == 1 ? 10 : 8;
	for (std::size_t attempt = 0; attempt < std::size(entrances) && remaining > 0 && enemies_.size() < limit; ++attempt) {
		const auto position = entrances[spawnIndex_++ % std::size(entrances)];
		const bool occupied = std::any_of(enemies_.begin(), enemies_.end(), [&](const Enemy& enemy) { return Length(Sub(enemy.position, position)) < 1.4f; });
		if (!occupied && Length(Sub(player_, position)) > 4.0f && CanMove(position, position, kEnemyMoveRadius)) {
			const bool shooter = room_ == 2;
			enemies_.push_back({position, shooter, shooter ? 3 : 2, 42 + remaining * 9});
			--remaining;
		}
	}
}

void GameScene::UpdateBoss(Enemy& boss) {
	constexpr float kTwoPi = 6.28318530718f;
	const bool secondPhase = boss.hp <= kBossHp / 2;
	bossMovePhase_ = std::fmod(bossMovePhase_ + (secondPhase ? 0.016f : 0.011f), kTwoPi);
	const Vec2 next{7.6f * std::sin(bossMovePhase_), 3.0f + 2.4f * std::cos(bossMovePhase_)};
	boss.position = Slide(boss.position, Sub(next, boss.position), kBossRadius);

	const Vec2 toward = Sub(player_, boss.position);
	boss.yaw = std::atan2(toward.x, toward.y);
	if (Length(toward) < EnemyRadius() + kPlayerRadius) {
		HitPlayer();
	}
	if (--boss.timer > 0) {
		return;
	}

	const auto emit = [&](float angle, float speed, ShotKind kind) {
		if (hostile_.size() >= kShotLimit) {
			return;
		}
		const Vec2 direction{std::sin(angle), std::cos(angle)};
		const Vec2 muzzle = Add(boss.position, Scale(direction, kBossRadius + 0.10f));
		if (!WallHit(boss.position, muzzle, 0.10f)) {
			hostile_.push_back({muzzle, Scale(direction, speed), 120, kind});
		}
	};

	const int pattern = bossPattern_ % 4;
	const float rotation = bossPattern_ * 0.38f;
	++bossPattern_;
	switch (pattern) {
	case 0: {
		const int count = secondPhase ? 24 : 18;
		for (int i = 0; i < count; ++i) {
			emit(rotation + kTwoPi * i / count, 0.14f, ShotKind::Ring);
		}
		break;
	}
	case 1:
		for (int i = -3; i <= 3; ++i) {
			emit(boss.yaw + i * 0.19f, 0.19f, ShotKind::Fan);
		}
		break;
	case 2:
		for (int arm = 0; arm < 4; ++arm) {
			for (int i = 0; i < 4; ++i) {
				emit(rotation + arm * kTwoPi / 4 + i * 0.24f, 0.12f + i * 0.026f, ShotKind::Spiral);
			}
		}
		break;
	case 3:
		for (int i = -2; i <= 2; ++i) {
			emit(boss.yaw + i * 0.15f, 0.24f, ShotKind::Burst);
			emit(boss.yaw + i * 0.15f + 0.075f, 0.125f, ShotKind::Burst);
		}
		break;
	}
	boss.timer = secondPhase ? 30 : 46;
}

void GameScene::UpdateEnemies() {
	if (enemies_.empty())
		return;
	if (room_ == 3) {
		UpdateBoss(enemies_.front());
		return;
	}
	RebuildPaths();
	for (Enemy& enemy : enemies_) {
		const Vec2 diff = Sub(player_, enemy.position);
		const bool hasShot = enemy.shooter && Length(diff) <= 13.0f && !WallHit(enemy.position, player_, 0);
		if (hasShot) {
			const float angle = std::atan2(diff.x, diff.y);
			enemy.yaw = angle;
			if (--enemy.timer <= 0) {
				for (float offset : {-0.24f, 0.0f, 0.24f}) {
					if (hostile_.size() >= kShotLimit)
						break;
					const float heading = angle + offset;
					hostile_.push_back({
					    enemy.position, {0.16f * std::sin(heading), 0.16f * std::cos(heading)}
                    });
				}
				enemy.timer = secondsLeft_ <= 25 ? 61 : 75;
			}
		} else {
			MoveEnemy(enemy);
		}
		if (Length(Sub(player_, enemy.position)) < kPlayerRadius + EnemyRadius())
			HitPlayer();
	}
}

void GameScene::UpdateCombat(bool mouseAimValid) {
	auto* input = KamataEngine::Input::GetInstance();
	if (cooldown_ > 0)
		--cooldown_;
	if (beamCooldown_ > 0)
		--beamCooldown_;
	if (beamFrames_ > 0)
		--beamFrames_;
	const bool fire = mouseAimValid && (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
	if (fire && cooldown_ == 0 && friendly_.size() < kShotLimit) {
		friendly_.push_back({player_, Scale(aim_, 0.48f)});
		cooldown_ = shotInterval_;
	}
	if (input->TriggerKey(DIK_Z) && beamCooldown_ == 0) {
		beamStart_ = player_;
		const Vec2 end = Add(player_, Scale(aim_, 24));
		float first = WallHit(player_, end, 0).value_or(1.0f);
		auto closest = enemies_.end();
		for (auto enemy = enemies_.begin(); enemy != enemies_.end(); ++enemy) {
			const auto hit = HitBox(
			    player_, end,
			    {
			        enemy->position, {EnemyRadius(), EnemyRadius()}
            });
			if (hit && *hit < first) {
				first = *hit;
				closest = enemy;
			}
		}
		if (closest != enemies_.end() && --closest->hp <= 0) {
			if (samples_.size() < sampleTransforms_.size())
				samples_.push_back({closest->position});
			enemies_.erase(closest);
		}
		beamEnd_ = Add(player_, Scale(Sub(end, player_), first));
		beamFrames_ = 6;
		beamCooldown_ = 70;
	}
}

void GameScene::UpdateShots() {
	for (auto shot = friendly_.begin(); shot != friendly_.end();) {
		const Vec2 next = Add(shot->position, shot->velocity);
		const auto wall = WallHit(shot->position, next, 0.06f);
		float first = wall.value_or(1.0f);
		auto closest = enemies_.end();
		for (auto enemy = enemies_.begin(); enemy != enemies_.end(); ++enemy) {
			const auto hit = HitBox(
			    shot->position, next,
			    {
			        enemy->position, {EnemyRadius(), EnemyRadius()}
            });
			if (hit && (*hit < first || (!wall && closest == enemies_.end() && *hit == first))) {
				first = *hit;
				closest = enemy;
			}
		}
		const bool hitEnemy = closest != enemies_.end();
		if (hitEnemy && --closest->hp <= 0) {
			if (samples_.size() < sampleTransforms_.size())
				samples_.push_back({closest->position});
			enemies_.erase(closest);
		}
		if (wall || hitEnemy || --shot->life <= 0) {
			shot = friendly_.erase(shot);
		} else {
			shot->position = next;
			++shot;
		}
	}
	for (auto shot = hostile_.begin(); shot != hostile_.end();) {
		const Vec2 next = Add(shot->position, shot->velocity);
		const auto wall = WallHit(shot->position, next, 0.10f);
		const auto hit = HitBox(
		    shot->position, next,
		    {
		        player_, {kPlayerRadius, kPlayerRadius}
        });
		const bool hitPlayer = hit && (!wall || *hit < *wall) && dashFrames_ <= 6;
		if (hitPlayer)
			HitPlayer();
		if (wall || hitPlayer || --shot->life <= 0) {
			shot = hostile_.erase(shot);
		} else {
			shot->position = next;
			++shot;
		}
	}
}

std::optional<GameScene::Vec2> GameScene::Project(Vec2 position) const {
	const float point[] = {position.x, 0.2f, position.y, 1.0f};
	float view[4]{}, clip[4]{};
	for (int row = 0; row < 4; ++row) {
		for (int col = 0; col < 4; ++col)
			view[col] += point[row] * camera_.matView.m[row][col];
	}
	for (int row = 0; row < 4; ++row) {
		for (int col = 0; col < 4; ++col)
			clip[col] += view[row] * camera_.matProjection.m[row][col];
	}
	if (clip[3] <= 0.000001f)
		return std::nullopt;
	return Vec2{(1 + clip[0] / clip[3]) * Width() * 0.5f, (1 - clip[1] / clip[3]) * Height() * 0.5f};
}

void GameScene::UpdateSamples() {
	for (auto flight = flights_.begin(); flight != flights_.end();) {
		if (++flight->age >= kFlightFrames) {
			score_ += 100;
			flight = flights_.erase(flight);
		} else {
			++flight;
		}
	}
	for (auto sample = samples_.begin(); sample != samples_.end();) {
		const Vec2 diff = Sub(player_, sample->position);
		const float distance = Length(diff);
		const bool clear = !WallHit(sample->position, player_, 0.03f);
		if (clear && distance <= 0.48f && flights_.size() < flightSprites_.size()) {
			flights_.push_back({Project(sample->position).value_or(Vec2{Width() / 2, Height() / 2})});
			sample = samples_.erase(sample);
			continue;
		}
		if (clear && distance <= 4.0f)
			sample->attracting = true;
		if (sample->attracting && clear) {
			sample->speed = (std::min)(0.27f, sample->speed + 0.015f);
			sample->position = Add(sample->position, Scale(Unit(diff), (std::min)(distance, sample->speed)));
		}
		++sample;
	}
}

void GameScene::UpdateCaption() {
	const HWND window = GetActiveWindow();
	if (!window)
		return;
	std::wstring title = L"Shinkaito | Room " + std::to_wstring(room_) + L"/3";
	if (won_)
		title += L" | CLEAR! R: Restart";
	else if (hp_ <= 0)
		title += L" | GAME OVER | R: Restart";
	else if (rewardPending_)
		title += L" | Reward: [1] Faster fire  [2] Max HP +1 / Heal +2";
	else if (doorsOpen_)
		title += L" | Go to the north door";
	else if (room_ < 3)
		title += L" | Survive: " + std::to_wstring(secondsLeft_) + L"s";
	else
		title += L" | BOSS";
	SetWindowTextW(window, title.c_str());
}

void GameScene::Update() {
	auto* input = KamataEngine::Input::GetInstance();
	if (input->TriggerKey(DIK_R)) {
		hp_ = maxHp_ = kStartHp;
		score_ = 0;
		shotInterval_ = 11;
		won_ = false;
		flights_.clear();
		LoadRoom(1);
		return;
	}
	UpdateSamples();
	if (won_ || hp_ <= 0) {
		UpdateGeometry();
		return;
	}
	UpdatePlayer();
	const bool mouseAimValid = UpdateAim();
	if (room_ < 3 && !doorsOpen_ && !rewardPending_) {
		UpdateSurvival(Clock::now());
		if (secondsLeft_ == 0)
			hostile_.clear();
	}
	UpdateCombat(mouseAimValid);
	UpdateShots();
	if (room_ == 3 || secondsLeft_ > 0) {
		UpdateEnemies();
	}

	if (hp_ <= 0) {
		UpdateGeometry();
		UpdateCaption();
		return;
	}
	const bool stageCleared = room_ < 3 ? secondsLeft_ == 0 : enemies_.empty();
	if (stageCleared && !doorsOpen_ && !rewardPending_) {
		enemies_.clear();
		hostile_.clear();
		if (room_ == 3) {
			won_ = true;
			doorsOpen_ = true;
		} else {
			rewardPending_ = true;
		}
		UpdateCaption();
	}
	if (rewardPending_) {
		const bool fireReward = input->TriggerKey(DIK_1);
		const bool hpReward = input->TriggerKey(DIK_2);
		if (fireReward || hpReward) {
			if (fireReward)
				shotInterval_ = (std::max)(5, shotInterval_ - 2);
			else {
				++maxHp_;
				hp_ = (std::min)(maxHp_, hp_ + 2);
			}
			rewardPending_ = false;
			doorsOpen_ = true;
			UpdateCaption();
		}
	}
	if (room_ < 3 && doorsOpen_ && player_.y >= 12.1f && std::abs(player_.x) < 1.6f) {
		LoadRoom(room_ + 1);
		return;
	}
	UpdateGeometry();
}

void GameScene::UpdateGeometry() {
	Pose(playerTransform_, player_, 0, {kPlayerScale, kPlayerScale, kPlayerScale}, std::atan2(aim_.x, aim_.y));
	std::size_t i = 0;
	for (const Enemy& enemy : enemies_) {
		const float size = room_ == 3 ? kBossScale : enemy.shooter ? kShooterScale : kSmallEnemyScale;
		Pose(enemyTransforms_[i++], enemy.position, 0, {size, size, size}, enemy.yaw);
	}
	i = 0;
	for (const Shot& shot : friendly_) {
		Pose(friendlyTransforms_[i++], shot.position, kShotY, {0.13f, 0.13f, 0.30f}, std::atan2(shot.velocity.x, shot.velocity.y));
	}
	i = 0;
	for (const Shot& shot : hostile_) {
		Pose(hostileTransforms_[i++], shot.position, kShotY, {0.24f, 0.22f, 0.24f});
	}
	i = 0;
	for (const Sample& sample : samples_) {
		Pose(sampleTransforms_[i++], sample.position, 0.2f, {0.23f, 0.23f, 0.23f}, 0.78f);
	}
	if (beamFrames_ > 0) {
		const Vec2 diff = Sub(beamEnd_, beamStart_);
		Pose(beamTransform_, Add(beamStart_, Scale(diff, 0.5f)), kShotY, {0.10f, 0.10f, Length(diff)}, std::atan2(diff.x, diff.y));
	}
}

void GameScene::Draw() {
	for (auto& tile : floorTiles_) {
		blockModel_->Draw(tile, camera_, Color(Paint::Floor));
	}
	for (auto& tile : wallTiles_) {
		blockModel_->Draw(tile, camera_, Color(Paint::Rock));
	}
	if (!doorsOpen_) {
		for (auto& tile : doorTiles_) {
			blockModel_->Draw(tile, camera_, Color(Paint::Closed));
		}
	}
	const Paint lamp = doorsOpen_ ? Paint::Open : rewardPending_ ? Paint::Lamp : Paint::Rock;
	blockModel_->Draw(lampTransform_, camera_, Color(lamp));
	const Paint player = invulnerable_ > 0 && (invulnerable_ / 4) % 2 ? Paint::Hurt : Paint::Player;
	playerModel_->Draw(playerTransform_, camera_, Color(player));

	std::size_t i = 0;
	for (const Enemy& enemy : enemies_) {
		const bool hasClearShot = Length(Sub(player_, enemy.position)) <= 13.0f && !WallHit(enemy.position, player_, 0);
		const bool charging = enemy.shooter && enemy.timer <= 24 && (room_ == 3 || hasClearShot);
		const Paint color = charging ? Paint::Warning : enemy.shooter ? Paint::Shooter : Paint::Enemy;
		enemyModel_->Draw(enemyTransforms_[i++], camera_, Color(color));
	}
	for (i = 0; i < friendly_.size(); ++i) {
		blockModel_->Draw(friendlyTransforms_[i], camera_, Color(Paint::Friendly));
	}
	i = 0;
	for (const Shot& shot : hostile_) {
		Paint paint = Paint::Hostile;
		switch (shot.kind) {
		case ShotKind::Fan:
			paint = Paint::Lamp;
			break;
		case ShotKind::Spiral:
			paint = Paint::Shooter;
			break;
		case ShotKind::Burst:
			paint = Paint::Sample;
			break;
		default:
			break;
		}
		blockModel_->Draw(hostileTransforms_[i++], camera_, Color(paint));
	}
	for (i = 0; i < samples_.size(); ++i) {
		blockModel_->Draw(sampleTransforms_[i], camera_, Color(Paint::Sample));
	}
	if (beamFrames_ > 0)
		blockModel_->Draw(beamTransform_, camera_, Color(Paint::Friendly));
}

void GameScene::DrawDigit(int slot, int value, float x, float y) {
	constexpr unsigned char masks[] = {63, 6, 91, 79, 102, 109, 125, 7, 127, 111};
	constexpr float layout[][4] = {
	    {2,  0,  12, 2},
        {14, 2,  2,  9},
        {14, 13, 2,  9},
        {2,  22, 12, 2},
        {0,  13, 2,  9},
        {0,  2,  2,  9},
        {2,  11, 12, 2},
	};
	for (int i = 0; i < 7; ++i) {
		if ((masks[value] & (1u << i)) == 0)
			continue;
		auto& sprite = digits_[slot][i];
		sprite->SetPosition({x + layout[i][0], y + layout[i][1]});
		sprite->SetSize({layout[i][2], layout[i][3]});
		sprite->SetColor(slot >= 5 && slot < 8 ? KamataEngine::Vector4{1, 0.4f, 0.45f, 1} : KamataEngine::Vector4{1, 0.84f, 0.40f, 1});
		sprite->Draw();
	}
}

void GameScene::DrawScoreUI() {
	const float right = Width() - 120.0f;
	int remainingScore = score_;
	for (int i = 4; i >= 0; --i) {
		DrawDigit(i, remainingScore % 10, right + 20.0f * i, 22);
		remainingScore /= 10;
	}
	DrawDigit(5, hp_, right, 54);
	DrawDigit(6, maxHp_, right + 26, 54);
	DrawDigit(8, room_, right, 86);
	const int objective = room_ < 3 ? secondsLeft_ : enemies_.empty() ? 0 : enemies_.front().hp;
	DrawDigit(9, objective / 10, Width() * 0.5f - 20.0f, 22);
	DrawDigit(10, objective % 10, Width() * 0.5f, 22);

	const Vec2 end{right - 8, 33};
	std::size_t i = 0;
	for (const Flight& flight : flights_) {
		const float t = static_cast<float>(flight.age) / kFlightFrames;
		Vec2 point = Add(Scale(flight.start, 1 - t), Scale(end, t));
		point.y -= 84.0f * 4 * t * (1 - t);
		flightSprites_[i]->SetPosition({point.x - 4, point.y - 4});
		flightSprites_[i++]->Draw();
	}
}
