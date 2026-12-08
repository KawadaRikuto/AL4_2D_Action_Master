#include "GameScene.h"
#include "WorldTransformUpdate.h"

#include <Windows.h>
#include <cstring>
#include <fstream>
#include <xaudio2.h>

#pragma comment(lib, "xaudio2.lib")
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
constexpr int kDashDuration = 14;
constexpr int kDashCooldownFrames = 41;
constexpr int kDodgeGraceFrames = 6;
constexpr float kBossBulletScale = 1.0f;
constexpr float kBossBulletRadius = 0.30f;
constexpr int kShakeDuration = 13;
constexpr float kPlayerScale = 1.20f;
constexpr float kPlayerRadius = 0.54f;
constexpr float kEnemyMoveRadius = 0.52f;
constexpr float kSmallEnemyModelWidth = 3.43706f;
constexpr float kSmallEnemyScale = 1.05f;
constexpr float kShooterScale = 1.18f;
constexpr float kBossScale = 3.45f / 2.154958f;
constexpr float kBossRadius = 1.75f;
constexpr int kFlightFrames = 36;
constexpr auto kBossWallInterval = std::chrono::seconds(8);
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

struct GameScene::SceneAudio {
	enum Sound { Title, Stage, Boss, Shot, Dash, Hit, Pickup, Confirm, Count };

	struct Clip {
		std::vector<BYTE> samples;
		IXAudio2SourceVoice* voice = nullptr;
	};

	IXAudio2* engine = nullptr;
	IXAudio2MasteringVoice* master = nullptr;
	std::array<Clip, Count> clips;
	Sound currentMusic = Count;

	~SceneAudio() {
		for (auto& clip : clips) {
			if (clip.voice) {
				clip.voice->DestroyVoice();
			}
		}
		if (master) {
			master->DestroyVoice();
		}
		if (engine) {
			engine->Release();
		}
	}

	void Initialize() {
		if (FAILED(XAudio2Create(&engine)) || FAILED(engine->CreateMasteringVoice(&master))) {
			return;
		}
		constexpr std::array<const char*, Count> paths{
		    "Resources/Audio/bgm_title.wav",      "Resources/Audio/bgm_stage.wav",     "Resources/Audio/bgm_boss.wav",          "Resources/Audio/se_player_shot.wav",
		    "Resources/Audio/se_player_dash.wav", "Resources/Audio/se_player_hit.wav", "Resources/Audio/se_crystal_pickup.wav", "Resources/Audio/se_ui_confirm.wav",
		};
		for (std::size_t i = 0; i < paths.size(); ++i) {
			LoadClip(clips[i], paths[i]);
		}
	}

	void LoadClip(Clip& clip, const char* path) {
		std::ifstream file(path, std::ios::binary);
		char header[12]{};
		if (!file.read(header, sizeof(header)) || std::memcmp(header, "RIFF", 4) != 0 || std::memcmp(header + 8, "WAVE", 4) != 0) {
			return;
		}

		WAVEFORMATEX format{};
		constexpr DWORD pcmFormatSize = 16;
		char id[4];
		DWORD size;
		while (file.read(id, sizeof(id)) && file.read(reinterpret_cast<char*>(&size), sizeof(size))) {
			const auto offset = file.tellg();
			if (std::memcmp(id, "fmt ", 4) == 0 && size >= pcmFormatSize) {
				file.read(reinterpret_cast<char*>(&format), pcmFormatSize);
			} else if (std::memcmp(id, "data", 4) == 0 && size > 0 && size <= XAUDIO2_MAX_BUFFER_BYTES) {
				clip.samples.resize(size);
				if (!file.read(reinterpret_cast<char*>(clip.samples.data()), size)) {
					return;
				}
			}
			if (!clip.samples.empty() && format.wFormatTag != 0) {
				break;
			}
			const auto chunkSize = static_cast<std::streamoff>(size) + static_cast<std::streamoff>(size & 1u);
			file.seekg(offset + chunkSize);
		}

		if (format.wFormatTag == WAVE_FORMAT_PCM && format.wBitsPerSample == 16 && !clip.samples.empty()) {
			engine->CreateSourceVoice(&clip.voice, &format);
		}
	}

	void Play(Sound sound, float volume, bool loop = false) {
		auto& clip = clips[sound];
		if (!clip.voice) {
			return;
		}
		clip.voice->Stop();
		clip.voice->FlushSourceBuffers();
		clip.voice->SetVolume(volume);
		XAUDIO2_BUFFER buffer{};
		buffer.AudioBytes = static_cast<UINT32>(clip.samples.size());
		buffer.pAudioData = clip.samples.data();
		buffer.Flags = XAUDIO2_END_OF_STREAM;
		buffer.LoopCount = loop ? XAUDIO2_LOOP_INFINITE : 0;
		if (SUCCEEDED(clip.voice->SubmitSourceBuffer(&buffer))) {
			clip.voice->Start();
		}
	}

	void SetMusic(Sound music) {
		if (currentMusic == music) {
			return;
		}
		if (currentMusic != Count && clips[currentMusic].voice) {
			clips[currentMusic].voice->Stop();
			clips[currentMusic].voice->FlushSourceBuffers();
		}
		currentMusic = music;
		if (music != Count) {
			Play(music, 0.28f, true);
		}
	}
};

GameScene::GameScene() : audio_(std::make_unique<SceneAudio>()) {}
GameScene::~GameScene() = default;

void GameScene::Pose(Transform& t, Vec2 p, float y, Vec3 scale, float yaw) {
	t.translation_ = {p.x, y, p.y};
	t.scale_ = scale;
	t.rotation_ = {0, yaw, 0};
	UpdateWorldTransform(t);
}

GameScene::Tint* GameScene::Color(Paint paint) { return &colors_[static_cast<int>(paint)]; }

void GameScene::Initialize() {
	using namespace KamataEngine;
	constexpr std::array<const char*, 5> playerParts{
	    "playerBodyPart", "playerFacePart", "playerHairPart", "playerLensPart", "playerLightPart",
	};
	for (std::size_t i = 0; i < playerParts.size(); ++i) {
		playerModels_[i].reset(Model::CreateFromOBJ(playerParts[i], true));
	}
	enemyModel_.reset(Model::CreateFromOBJ("BossEnemy", true));
	enemySmallModel_.reset(Model::CreateFromOBJ("enemySmall", true));
	blockModel_.reset(Model::CreateFromOBJ("block", true));
	groundModel_.reset(Model::CreateFromOBJ("ground", false));
	expCrystalModel_.reset(Model::CreateFromOBJ("expCrystal", false));
	playerBulletModel_.reset(Model::CreateFromOBJ("playerBullet", false));
	enemyBulletModel_.reset(Model::CreateFromOBJ("enemyBullet", false));
	camera_.Initialize();
	constexpr float pitch = 65.0f * 3.14159265358979323846f / 180.0f;
	const float down = std::sin(pitch);
	const float forward = std::cos(pitch);
	camera_.rotation_ = {pitch, 0, 0};
	camera_.UpdateMatrix();

	// 手前の辺は透視投影で大きく見えるため、四隅と壁の高さを確認する。
	constexpr float frameLimit = 0.96f;
	float cameraDistance = 1.0f;
	for (float x : {-21.25f, 21.25f}) {
		for (float z : {-12.5f, 12.5f}) {
			for (float y : {-0.61f, 0.5f}) {
				const float depthOffset = z * forward - y * down;
				const float viewY = z * down + y * forward;
				const float horizontal = std::abs(x) * camera_.matProjection.m[0][0];
				const float vertical = std::abs(viewY) * camera_.matProjection.m[1][1];
				const float required = (std::max)(horizontal, vertical) / frameLimit - depthOffset;
				cameraDistance = (std::max)(cameraDistance, required);
			}
		}
	}
	baseCameraPosition_ = {0, cameraDistance * down, -cameraDistance * forward};
	baseCameraDistance_ = cameraDistance;
	camera_.translation_ = baseCameraPosition_;
	camera_.UpdateMatrix();

	for (auto* transform : {&playerTransform_, &lampTransform_}) {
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
	initialize(flightTransforms_);

	const Vector4 palette[] = {
	    {0.07f, 0.16f, 0.24f, 1},
        {0.25f, 0.39f, 0.45f, 1},
        {0.55f, 0.93f, 1,     1},
        {1,     0.4f,  0.45f, 1},
        {0.48f, 0.91f, 0.76f, 1},
        {0.73f, 0.55f, 1,     1},
	    {1,     0.86f, 0.36f, 1},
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
	for (std::size_t value = 0; value < 10; ++value) {
		const auto digitTexture = TextureManager::Load("NumberUI/" + std::to_string(value) + ".png");
		for (auto& slot : digits_) {
			slot[value].reset(Sprite::Create(digitTexture, {0, 0}));
			slot[value]->SetSize({30.0f, 30.0f});
		}
	}
	const auto heartTexture = TextureManager::Load("PlayerHP.png");
	for (auto& heart : hpHearts_) {
		heart.reset(Sprite::Create(heartTexture, {0, 0}));
		heart->SetSize({48.0f, 48.0f});
	}
	bossHpBack_.reset(Sprite::Create(TextureManager::Load("BossHPBack.png"), {0, 0}));
	bossHpFill_.reset(Sprite::Create(TextureManager::Load("BossHPFill.png"), {0, 0}));
	dashGaugeBack_.reset(Sprite::Create(TextureManager::Load("DashGaugeBack.png"), {0, 0}));
	dashGaugeFill_.reset(Sprite::Create(TextureManager::Load("DashGaugeFill.png"), {0, 0}));
	operationUI_.reset(Sprite::Create(TextureManager::Load("OperationUI.png"), {16.0f, Height() - 160.0f}));
	operationUI_->SetSize({288.0f, 144.0f});
	timerLeftUI_.reset(Sprite::Create(TextureManager::Load("TimerLeft.png"), {0, 0}));
	timerRightUI_.reset(Sprite::Create(TextureManager::Load("TimerRight.png"), {0, 0}));
	timerLeftUI_->SetSize({150.0f, 50.0f});
	timerRightUI_->SetSize({150.0f, 50.0f});
	bossObjectiveUI_.reset(Sprite::Create(TextureManager::Load("BossUI.png"), {0, 0}));
	bossObjectiveUI_->SetSize({150.0f, 50.0f});
	titleUI_.reset(Sprite::Create(TextureManager::Load("TitleUI.png"), {0, 0}));
	titleUI_->SetSize({Width(), Height()});
	subTitleUI_.reset(Sprite::Create(TextureManager::Load("SubTitleUI.png"), {0, 0}));
	subTitleUI_->SetSize({Width(), Height()});
	gameOverUI_.reset(Sprite::Create(TextureManager::Load("GameOverUI.png"), {0, 0}));
	gameClearUI_.reset(Sprite::Create(TextureManager::Load("GameClearUI.png"), {0, 0}));
	gameOverUI_->SetSize({Width(), Height()});
	gameClearUI_->SetSize({Width(), Height()});
	returnTitleUI_.reset(Sprite::Create(TextureManager::Load("ReturnTitleUI.png"), {0, 0}));
	returnTitleUI_->SetSize({Width(), Height()});
	// 床面と画面の上下端の交点を求め、壁の外まで床を敷く。
	constexpr float tileSize = 2.5f;
	constexpr float floorY = -0.51f;
	constexpr float firstTileX = -20.0f;
	constexpr float firstTileZ = -11.25f;
	const float projectionX = camera_.matProjection.m[0][0];
	const float projectionY = camera_.matProjection.m[1][1];
	const float floorDepth = cameraDistance - floorY * down;
	const auto floorZAtScreenEdge = [&](float ndcY) { return (ndcY * floorDepth - floorY * forward * projectionY) / (down * projectionY - ndcY * forward); };
	const float nearZ = floorZAtScreenEdge(-1.0f);
	const float farZ = floorZAtScreenEdge(1.0f);
	const float halfWidth = (floorDepth + farZ * forward) / projectionX;

	// タイルの並びを保ち、画面シェイクに備えて外周をさらに1列ずつ広げる。
	const int firstColumn = static_cast<int>(std::floor((-halfWidth - firstTileX) / tileSize)) - 1;
	const int lastColumn = static_cast<int>(std::ceil((halfWidth - firstTileX) / tileSize)) + 1;
	const int firstRow = static_cast<int>(std::floor((nearZ - firstTileZ) / tileSize)) - 1;
	const int lastRow = static_cast<int>(std::ceil((farZ - firstTileZ) / tileSize)) + 1;
	for (int z = firstRow; z <= lastRow; ++z) {
		for (int x = firstColumn; x <= lastColumn; ++x) {
			auto& tile = floorTiles_.emplace_back();
			tile.Initialize();
			Pose(tile, {firstTileX + x * tileSize, firstTileZ + z * tileSize}, floorY - 0.05f, {tileSize, 0.1f, tileSize});
		}
	}
	Pose(lampTransform_, {0, 10}, 0.35f, {0.92f, 0.92f, 0.92f});
	for (std::size_t i = 0; i < doorTiles_.size(); ++i) {
		Pose(doorTiles_[i], {static_cast<float>(i) - 1.5f, 12}, 0, {1, 1, 1});
	}
	audio_->Initialize();
	LoadRoom(1);
	titleStartedAt_ = Clock::now();
}

void GameScene::LoadRoom(int number) {
	room_ = number;
	audio_->SetMusic(scene_ == Scene::Title ? SceneAudio::Title : room_ == 3 ? SceneAudio::Boss : SceneAudio::Stage);
	shakeFrames_ = 0;
	shakeOffset_ = {};
	camera_.translation_ = baseCameraPosition_;
	camera_.UpdateMatrix();
	player_ = {0, -9};
	enemies_.clear();
	friendly_.clear();
	hostile_.clear();
	samples_.clear();
	doorsOpen_ = false;
	dodgeInvulnerableFrames_ = 0;
	dashFrames_ = dashCooldown_ = invulnerable_ = cooldown_ = 0;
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
		// ステージ1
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
		// ステージ2
		enemies_ = {
		    {{-12, 4}, true, 3, 45 },
            {{12, 5},  true, 3, 68 },
            {{-6, 8},  true, 3, 84 },
            {{6, 8},   true, 3, 103}
        };
	} else {
		bossWallsHorizontal_ = false;
		nextBossWallSwitch_ = now + kBossWallInterval;
		walls_.resize(walls_.size() + 2);
		SetBossWalls();
		enemies_ = {
		    {{0, 5}, true, kBossHp, 76}
        };
	}
	BuildWallTiles();
	RebuildPaths();
	UpdateGeometry();
}

void GameScene::SetBossWalls() {
	Box& first = walls_[walls_.size() - 2];
	Box& second = walls_.back();
	if (bossWallsHorizontal_) {
		first = {
		    {0,    8.5f },
            {7.0f, 0.65f}
        };
		second = {
		    {0,    -8.5f},
            {7.0f, 0.65f}
        };
	} else {
		first = {
		    {-11.0f, 0   },
            {0.8f,   4.0f}
        };
		second = {
		    {11.0f, 0   },
            {0.8f,  4.0f}
        };
	}
}

void GameScene::UpdateBossWalls(Clock::time_point now) {
	if (now < nextBossWallSwitch_) {
		return;
	}
	nextBossWallSwitch_ = now + kBossWallInterval;
	bossWallsHorizontal_ = !bossWallsHorizontal_;
	SetBossWalls();

	// モデルの見た目にも余裕を持たせ、移動先が他の壁と重ならないことを確認する。
	constexpr float clearance = 0.90f;
	constexpr float separation = 0.02f;
	for (std::size_t i = walls_.size() - 2; i < walls_.size(); ++i) {
		const Box& wall = walls_[i];
		const Vec2 offset = Sub(player_, wall.center);
		const Vec2 paddedHalf = Add(wall.half, {clearance, clearance});
		if (std::abs(offset.x) > paddedHalf.x || std::abs(offset.y) > paddedHalf.y) {
			continue;
		}
		const Vec2 exitDistance = Add(paddedHalf, {separation, separation});
		const std::array<Vec2, 4> exits{
		    {
             {wall.center.x - exitDistance.x, player_.y},
             {wall.center.x + exitDistance.x, player_.y},
             {player_.x, wall.center.y - exitDistance.y},
             {player_.x, wall.center.y + exitDistance.y},
		     }
        };
		Vec2 nearest = player_;
		float nearestDistance = 0.0f;
		for (const Vec2& exit : exits) {
			const float distance = Length(Sub(exit, player_));
			if ((nearestDistance == 0.0f || distance < nearestDistance) && CanMove(exit, exit, clearance)) {
				nearest = exit;
				nearestDistance = distance;
			}
		}
		player_ = nearest;
	}
	BuildWallTiles();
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
	if (dodgeInvulnerableFrames_ > 0)
		--dodgeInvulnerableFrames_;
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
		dashFrames_ = kDashDuration;
		dodgeInvulnerableFrames_ = kDashDuration + kDodgeGraceFrames;
		dashCooldown_ = kDashCooldownFrames;
		audio_->Play(SceneAudio::Dash, 0.34f);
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
	const auto target = UnprojectNdc({nx, ny}, kShotY);
	if (!target) {
		return false;
	}

	const Vec2 difference = Sub(*target, player_);
	if (Length(difference) <= 0.001f) {
		return false;
	}
	aim_ = Unit(difference);
	return true;
}

std::optional<GameScene::Vec2> GameScene::UnprojectNdc(Vec2 ndc, float height) const {
	float vp[4][4]{};
	for (int row = 0; row < 4; ++row) {
		for (int column = 0; column < 4; ++column) {
			for (int k = 0; k < 4; ++k) {
				vp[row][column] += camera_.matView.m[row][k] * camera_.matProjection.m[k][column];
			}
		}
	}
	const float a = vp[0][0] - ndc.x * vp[0][3];
	const float b = vp[2][0] - ndc.x * vp[2][3];
	const float c = vp[0][1] - ndc.y * vp[0][3];
	const float d = vp[2][1] - ndc.y * vp[2][3];
	const float w = vp[3][3] + height * vp[1][3];
	const float e = ndc.x * w - vp[3][0] - height * vp[1][0];
	const float f = ndc.y * w - vp[3][1] - height * vp[1][1];
	const float determinant = a * d - b * c;
	if (std::abs(determinant) <= 0.000001f) {
		return std::nullopt;
	}

	const Vec2 point{(e * d - b * f) / determinant, (a * f - e * c) / determinant};
	if (!std::isfinite(point.x) || !std::isfinite(point.y) || point.x * vp[0][3] + point.y * vp[2][3] + w <= 0.000001f) {
		return std::nullopt;
	}
	return point;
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

bool GameScene::IsDodgeInvulnerable() const { return dodgeInvulnerableFrames_ > 0; }

void GameScene::HitPlayer() {
	if (invulnerable_ == 0 && !IsDodgeInvulnerable() && hp_ > 0) {
		--hp_;
		audio_->Play(SceneAudio::Hit, 0.55f);
		if (hp_ == 0) {
			audio_->SetMusic(SceneAudio::Count);
		}
		invulnerable_ = 52;
		shakeFrames_ = kShakeDuration;
	}
}

float GameScene::EnemyRadius() const { return room_ == 3 ? kBossRadius : kEnemyMoveRadius; }

void GameScene::UpdateSurvival(Clock::time_point now) {
	const int seconds = static_cast<int>(std::chrono::ceil<std::chrono::seconds>(survivalDeadline_ - now).count());
	if (seconds != secondsLeft_) {
		secondsLeft_ = (std::max)(0, seconds);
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
	const std::size_t limit = room_ == 1 ? 12 : 7;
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
		if (!WallHit(boss.position, muzzle, kBossBulletRadius)) {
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
	boss.timer = secondPhase ? 45 : 60;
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
	if (cooldown_ > 0)
		--cooldown_;
	const bool fire = mouseAimValid && (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
	if (fire && cooldown_ == 0 && friendly_.size() < kShotLimit) {
		friendly_.push_back({player_, Scale(aim_, 0.48f)});
		cooldown_ = kShotInterval;
		audio_->Play(SceneAudio::Shot, 0.25f);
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
			DropSamples(closest->position);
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
		const float extraRadius = room_ == 3 ? kBossBulletRadius : 0.0f;
		const auto wall = WallHit(shot->position, next, room_ == 3 ? kBossBulletRadius : 0.10f);
		const float hitRadius = kPlayerRadius + extraRadius;
		const auto hit = HitBox(
		    shot->position, next,
		    {
		        player_, {hitRadius, hitRadius}
        });
		const bool hitPlayer = hit && (!wall || *hit < *wall) && !IsDodgeInvulnerable();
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

std::optional<GameScene::Vec2> GameScene::Project(Vec2 position, float height) const {
	const float point[] = {position.x, height, position.y, 1.0f};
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

void GameScene::DropSamples(Vec2 position) {
	const int count = room_ == 2 ? 2 : 1;
	for (int i = 0; i < count; ++i) {
		auto& sample = samples_.emplace_back();
		sample.transform.Initialize();
		const Vec2 offset{count == 2 ? (i == 0 ? -0.36f : 0.36f) : 0.0f, 0.0f};
		sample.position = Slide(position, offset, 0.03f);
	}
}

void GameScene::UpdateSamples() {
	const int scoreBeforePickup = score_;
	for (auto flight = flights_.begin(); flight != flights_.end();) {
		if (++flight->age >= kFlightFrames) {
			score_ += 100;
			flight = flights_.erase(flight);
		} else {
			++flight;
		}
	}
	if (score_ != scoreBeforePickup) {
		audio_->Play(SceneAudio::Pickup, 0.42f);
	}
	for (auto sample = samples_.begin(); sample != samples_.end();) {
		const Vec2 diff = Sub(player_, sample->position);
		const float distance = Length(diff);
		const bool clear = !WallHit(sample->position, player_, 0.03f);
		if ((doorsOpen_ || (clear && distance <= 0.48f)) && flights_.size() < flightTransforms_.size()) {
			flights_.push_back({Project(sample->position, 0.32f).value_or(Vec2{Width() / 2, Height() / 2})});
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

void GameScene::UpdateTitle() {
	constexpr float twoPi = 6.28318530718f;
	const float nextAngle = std::fmod(titlePatrolAngle_ + 0.025f, twoPi);
	std::size_t index = 0;
	for (Enemy& enemy : enemies_) {
		const float offset = static_cast<float>(index++) * 1.2f;
		const float current = titlePatrolAngle_ + offset;
		const float next = nextAngle + offset;
		const Vec2 delta{
		    1.5f * (std::sin(next) - std::sin(current)),
		    0.8f * (std::cos(next) - std::cos(current)),
		};
		enemy.position = Add(enemy.position, delta);
		enemy.yaw = std::atan2(delta.x, delta.y);
	}
	titlePatrolAngle_ = nextAngle;
	UpdateGeometry();
}

void GameScene::ResetRun() {
	hp_ = maxHp_ = kStartHp;
	score_ = 0;
	won_ = false;
	flights_.clear();
	aim_ = {0, 1};
	wasRightMouseDown_ = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
	LoadRoom(1);
}

void GameScene::Update() {
	auto* input = KamataEngine::Input::GetInstance();
	if (scene_ == Scene::Title) {
		if (input->TriggerKey(DIK_SPACE)) {
			audio_->Play(SceneAudio::Confirm, 0.45f);
			scene_ = Scene::Gameplay;
			LoadRoom(1);
		} else {
			UpdateTitle();
		}
		return;
	}

	if ((won_ || hp_ <= 0) && input->TriggerKey(DIK_SPACE)) {
		audio_->Play(SceneAudio::Confirm, 0.45f);
		scene_ = Scene::Title;
		titlePatrolAngle_ = 0.0f;
		ResetRun();
		titleStartedAt_ = Clock::now();
		return;
	}

#ifdef _DEBUG
	if (input->TriggerKey(DIK_R)) {
		ResetRun();
		return;
	}

	if (room_ < 3 && input->TriggerKey(DIK_F)) {
		if (hp_ <= 0) {
			hp_ = maxHp_;
		}
		LoadRoom(room_ + 1);
		return;
	}
#endif
	UpdateScreenShake();
	UpdateSamples();
	if (won_ || hp_ <= 0) {
		UpdateGeometry();
		return;
	}
	if (room_ == 3) {
		UpdateBossWalls(Clock::now());
	}
	UpdatePlayer();
	const bool mouseAimValid = UpdateAim();
	if (room_ < 3 && !doorsOpen_) {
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
		return;
	}
	const bool stageCleared = room_ < 3 ? secondsLeft_ == 0 : enemies_.empty();
	if (stageCleared && !doorsOpen_) {
		enemies_.clear();
		hostile_.clear();
		doorsOpen_ = true;
		won_ = room_ == 3;
		if (won_) {
			audio_->SetMusic(SceneAudio::Count);
		}
	}
	if (room_ < 3 && doorsOpen_ && samples_.empty() && player_.y >= 12.1f && std::abs(player_.x) < 1.6f) {
		LoadRoom(room_ + 1);
		return;
	}
	UpdateGeometry();
}

void GameScene::UpdateScreenShake() {
	if (shakeFrames_ == 0 && shakeOffset_.x == 0 && shakeOffset_.y == 0) {
		return;
	}

	shakeOffset_ = {};
	if (shakeFrames_ > 0) {
		const float strength = static_cast<float>(shakeFrames_) / kShakeDuration;
		const float frame = static_cast<float>(kShakeDuration - shakeFrames_);
		shakeOffset_ = {10.0f * strength * std::cos(frame * 2.0f), 7.0f * strength * std::sin(frame * 2.7f)};
		--shakeFrames_;
	}

	const auto& projection = camera_.matProjection.m;
	const auto& view = camera_.matView.m;
	const float x = shakeOffset_.x * 2.0f * baseCameraDistance_ / (Width() * projection[0][0]);
	const float y = shakeOffset_.y * 2.0f * baseCameraDistance_ / (Height() * projection[1][1]);
	camera_.translation_ = {
	    baseCameraPosition_.x - x * view[0][0] + y * view[0][1],
	    baseCameraPosition_.y - x * view[1][0] + y * view[1][1],
	    baseCameraPosition_.z - x * view[2][0] + y * view[2][1],
	};
	camera_.UpdateMatrix();
}

void GameScene::UpdateGeometry() {
	Pose(playerTransform_, player_, 0, {kPlayerScale, kPlayerScale, kPlayerScale}, std::atan2(aim_.x, aim_.y));
	std::size_t i = 0;
	for (const Enemy& enemy : enemies_) {
		const float size = room_ == 3 ? kBossScale : (enemy.shooter ? kShooterScale : kSmallEnemyScale) / kSmallEnemyModelWidth;
		Pose(enemyTransforms_[i++], enemy.position, 0, {size, size, size}, enemy.yaw);
	}
	i = 0;
	for (const Shot& shot : friendly_) {
		Pose(friendlyTransforms_[i++], shot.position, kShotY, {0.56f, 0.56f, 0.56f}, std::atan2(shot.velocity.x, shot.velocity.y));
	}
	i = 0;
	for (const Shot& shot : hostile_) {
		const float scale = room_ == 3 ? kBossBulletScale : 0.46f;
		Pose(hostileTransforms_[i++], shot.position, kShotY, {scale, scale, scale});
	}
	for (auto& sample : samples_) {
		Pose(sample.transform, sample.position, 0.32f, {0.46f, 0.46f, 0.46f}, 0.78f);
	}
}

void GameScene::Draw() {
	for (auto& tile : floorTiles_) {
		groundModel_->Draw(tile, camera_);
	}
	for (auto& tile : wallTiles_) {
		blockModel_->Draw(tile, camera_);
	}
	if (!doorsOpen_) {
		for (auto& tile : doorTiles_) {
			blockModel_->Draw(tile, camera_, Color(Paint::Closed));
		}
	}
	const Paint lamp = doorsOpen_ ? Paint::Open : Paint::Rock;
	blockModel_->Draw(lampTransform_, camera_, Color(lamp));
	if (scene_ == Scene::Gameplay) {
		const bool playerHurt = invulnerable_ > 0 && (invulnerable_ / 4) % 2;
		for (auto& model : playerModels_) {
			if (playerHurt) {
				model->Draw(playerTransform_, camera_, Color(Paint::Hurt));
			} else {
				model->Draw(playerTransform_, camera_);
			}
		}
	}

	std::size_t i = 0;
	for (const Enemy& enemy : enemies_) {
		const bool hasClearShot = Length(Sub(player_, enemy.position)) <= 13.0f && !WallHit(enemy.position, player_, 0);
		const bool charging = enemy.shooter && enemy.timer <= 24 && (room_ == 3 || hasClearShot);
		const Paint color = charging ? Paint::Warning : enemy.shooter ? Paint::Shooter : Paint::Enemy;
		auto& model = room_ == 3 ? enemyModel_ : enemySmallModel_;
		model->Draw(enemyTransforms_[i++], camera_, Color(color));
	}
	if (scene_ == Scene::Title) {
		return;
	}
	for (i = 0; i < friendly_.size(); ++i) {
		playerBulletModel_->Draw(friendlyTransforms_[i], camera_);
	}
	for (i = 0; i < hostile_.size(); ++i) {
		enemyBulletModel_->Draw(hostileTransforms_[i], camera_);
	}
	for (auto& sample : samples_) {
		expCrystalModel_->Draw(sample.transform, camera_);
	}

	// 画面上の回収軌道を、壁より上の平面へ戻して元のモデルを描く。
	const Vec2 scorePosition{Width() - 128.0f, 33.0f};
	constexpr float flightHeight = 3.0f;
	i = 0;
	for (const Flight& flight : flights_) {
		const float t = static_cast<float>(flight.age) / kFlightFrames;
		Vec2 point = Add(Scale(flight.start, 1 - t), Scale(scorePosition, t));
		point.y -= 84.0f * 4 * t * (1 - t);
		point = Add(point, shakeOffset_);
		const Vec2 ndc{2.0f * point.x / Width() - 1.0f, 1.0f - 2.0f * point.y / Height()};
		const auto position = UnprojectNdc(ndc, flightHeight);
		if (position) {
			auto& transform = flightTransforms_[i++];
			constexpr float scale = 0.69f;
			Pose(transform, *position, flightHeight, {scale, scale, scale}, t * 6.2831853f);
			expCrystalModel_->Draw(transform, camera_);
		}
	}
}

void GameScene::DrawDigit(int slot, int value, float x, float y) {
	if (value < 0 || value > 9) {
		return;
	}

	auto& sprite = digits_[slot][value];
	sprite->SetPosition({x - 7.0f + shakeOffset_.x, y - 3.0f + shakeOffset_.y});
	sprite->SetColor({1, 0.84f, 0.40f, 1});
	sprite->Draw();
}

void GameScene::DrawGauge(Sprite& background, Sprite& fill, Vec2 position, Vec2 size, float ratio) {
	background.SetPosition(position);
	background.SetSize(size);
	background.Draw();

	const float amount = std::clamp(ratio, 0.0f, 1.0f);
	if (amount > 0.0f) {
		// 添付の背景と塗り画像の寸法差に合わせて、四辺に4pxの余白を取る。
		fill.SetPosition(Add(position, {4.0f, 4.0f}));
		fill.SetSize({(size.x - 8.0f) * amount, size.y - 8.0f});
		fill.Draw();
	}
}

void GameScene::DrawScoreUI() {
	if (scene_ == Scene::Title) {
		titleUI_->Draw();
		constexpr auto blinkInterval = std::chrono::milliseconds(500);
		const auto intervals = (Clock::now() - titleStartedAt_) / blinkInterval;
		if (intervals % 2 == 0) {
			subTitleUI_->Draw();
		}
		return;
	}
	if (hp_ <= 0) {
		gameOverUI_->Draw();
		returnTitleUI_->Draw();
		return;
	}
	if (won_) {
		gameClearUI_->Draw();
		returnTitleUI_->Draw();
		return;
	}
	if (room_ == 1) {
		operationUI_->Draw();
	}
	const float right = Width() - 120.0f;
	int remainingScore = score_;
	for (int i = 4; i >= 0; --i) {
		DrawDigit(i, remainingScore % 10, right + 20.0f * i, 22);
		remainingScore /= 10;
	}
	const int heartCount = (std::min)(maxHp_, static_cast<int>(hpHearts_.size()));
	for (int i = 0; i < heartCount; ++i) {
		auto& heart = hpHearts_[i];
		heart->SetPosition({16.0f + 40.0f * i + shakeOffset_.x, 12.0f + shakeOffset_.y});
		heart->SetColor(i < hp_ ? KamataEngine::Vector4{1, 1, 1, 1} : KamataEngine::Vector4{0.32f, 0.32f, 0.32f, 1});
		heart->Draw();
	}
	DrawDigit(5, room_, right, 86);
	if (dashCooldown_ > 0 && hp_ > 0 && !won_) {
		const auto head = Project(player_, 1.84f * kPlayerScale);
		if (head) {
			constexpr Vec2 gaugeSize{76.0f, 14.0f};
			const Vec2 position{
			    std::clamp(head->x - gaugeSize.x * 0.5f, 4.0f, Width() - gaugeSize.x - 4.0f),
			    std::clamp(head->y - gaugeSize.y - 8.0f, 4.0f, Height() - gaugeSize.y - 4.0f),
			};
			const float dashReady = 1.0f - static_cast<float>(dashCooldown_) / kDashCooldownFrames;
			DrawGauge(*dashGaugeBack_, *dashGaugeFill_, position, gaugeSize, dashReady);
		}
	}

	if (room_ < 3) {
		const float center = Width() * 0.5f;
		// 画像内の透明な余白を含めて、文字を数字の両側に揃える。
		timerLeftUI_->SetPosition({center - 130.0f + shakeOffset_.x, 11.0f + shakeOffset_.y});
		timerRightUI_->SetPosition({center + 13.0f + shakeOffset_.x, 11.0f + shakeOffset_.y});
		timerLeftUI_->Draw();
		DrawDigit(6, secondsLeft_ / 10, center - 20.0f, 22);
		DrawDigit(7, secondsLeft_ % 10, center, 22);
		timerRightUI_->Draw();
	} else if (!enemies_.empty()) {
		bossObjectiveUI_->SetPosition({Width() * 0.5f - 75.0f + shakeOffset_.x, 11.0f + shakeOffset_.y});
		bossObjectiveUI_->Draw();
		const Enemy& boss = enemies_.front();
		constexpr float bossGaugeHeight = 2.596468f * kBossScale;
		if (const auto head = Project(boss.position, bossGaugeHeight)) {
			constexpr Vec2 size{160.0f, 16.0f};
			const Vec2 position{
			    std::clamp(head->x - size.x * 0.5f, 4.0f, Width() - size.x - 4.0f),
			    std::clamp(head->y - size.y - 8.0f, 4.0f, Height() - size.y - 4.0f),
			};
			const float bossHp = static_cast<float>(boss.hp) / kBossHp;
			DrawGauge(*bossHpBack_, *bossHpFill_, position, size, bossHp);
		}
	}
}
