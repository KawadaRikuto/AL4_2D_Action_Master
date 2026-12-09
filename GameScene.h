#pragma once

#include "KamataEngine.h"

#include <array>
#include <chrono>
#include <list>
#include <memory>
#include <optional>
#include <vector>

class GameScene {
public:
	GameScene();
	~GameScene();
	void Initialize();
	void Update();
	void Draw();
	void DrawScoreUI();

private:
	struct SceneAudio;
	std::unique_ptr<SceneAudio> audio_;
	using Vec2 = KamataEngine::Vector2;
	using Vec3 = KamataEngine::Vector3;
	using Transform = KamataEngine::WorldTransform;
	using Tint = KamataEngine::ObjectColor;
	using Sprite = KamataEngine::Sprite;

	struct Box {
		Vec2 center;
		Vec2 half;
	};
	struct Enemy {
		Vec2 position;
		bool shooter;
		int hp;
		int timer;
		int waypoint = -1;
		float yaw = 0.0f;
	};
	enum class ShotKind { Normal, Ring, Fan, Spiral, Burst };
	struct Shot {
		Vec2 position;
		Vec2 velocity;
		int life = 120;
		ShotKind kind = ShotKind::Normal;
	};
	struct Sample {
		Vec2 position;
		float speed = 0.0f;
		bool attracting = false;
		Transform transform;
	};
	struct Flight {
		Vec2 start;
		int age = 0;
	};
	static constexpr int kHalfX = 20;
	static constexpr int kHalfZ = 12;
	static constexpr int kColumns = 2 * kHalfX + 1;
	static constexpr int kRows = 2 * kHalfZ + 1;
	static constexpr int kUnreachable = kColumns * kRows + 1;
	static constexpr int kBossHp = 56;
	static constexpr int kStartHp = 7;
	static constexpr int kEnemyLimit = 14;
	using Clock = std::chrono::steady_clock;
	static constexpr int kShotLimit = 144;
	enum class Paint { Floor, Rock, Player, Hurt, Enemy, Shooter, Warning, Hostile, Sample, Lamp, Closed, Open, Count };

	void LoadRoom(int number);
	void ResetRun();
	void UpdateTitle();
	void UpdatePlayer();
	bool UpdateAim();
	void UpdateEnemies();
	void UpdateSurvival(Clock::time_point now);
	void UpdateBoss(Enemy& boss);
	void SetBossWalls();
	void UpdateBossWalls(Clock::time_point now);
	float EnemyRadius() const;
	void UpdateCombat(bool mouseAimValid);
	void UpdateShots();
	void DropSamples(Vec2 position);
	void UpdateSamples();
	void UpdateGeometry();
	void UpdateScreenShake();
	void BuildWallTiles();
	void RebuildPaths();
	void MoveEnemy(Enemy& enemy);
	bool IsDodgeInvulnerable() const;
	void HitPlayer();

	bool CanMove(Vec2 from, Vec2 to, float radius) const;
	Vec2 Slide(Vec2 position, Vec2 delta, float radius) const;
	std::optional<float> WallHit(Vec2 from, Vec2 to, float padding) const;
	static std::optional<float> HitBox(Vec2 from, Vec2 to, Box box);
	static int Cell(Vec2 position);
	static Vec2 Center(int cell);
	static void Pose(Transform& transform, Vec2 position, float height, Vec3 scale, float yaw = 0.0f);
	std::optional<Vec2> Project(Vec2 position, float height) const;
	std::optional<Vec2> UnprojectNdc(Vec2 ndc, float height) const;
	Tint* Color(Paint paint);
	void DrawGauge(Sprite& background, Sprite& fill, Vec2 position, Vec2 size, float ratio);
	void DrawDigit(int slot, int value, float x, float y);

	KamataEngine::Camera camera_;
	Vec3 baseCameraPosition_{};
	float baseCameraDistance_ = 0.0f;
	Vec2 shakeOffset_{};
	int shakeFrames_ = 0;
	std::array<std::unique_ptr<KamataEngine::Model>, 3> playerModels_;
	std::unique_ptr<KamataEngine::Model> enemyModel_, enemySmallModel_;
	std::unique_ptr<KamataEngine::Model> blockModel_;
	std::unique_ptr<KamataEngine::Model> groundModel_;
	std::unique_ptr<KamataEngine::Model> expCrystalModel_;
	std::unique_ptr<KamataEngine::Model> playerBulletModel_;
	std::unique_ptr<KamataEngine::Model> enemyBulletModel_;
	std::array<Tint, static_cast<int>(Paint::Count)> colors_;
	Transform playerTransform_, lampTransform_;
	std::list<Transform> floorTiles_;
	std::list<Transform> wallTiles_;
	std::array<Transform, 4> doorTiles_;
	std::array<Transform, kEnemyLimit> enemyTransforms_;
	std::array<Transform, kShotLimit> friendlyTransforms_, hostileTransforms_;
	std::array<std::array<std::unique_ptr<Sprite>, 10>, 8> digits_;
	std::array<std::unique_ptr<Sprite>, kStartHp> hpHearts_;
	std::unique_ptr<Sprite> operationUI_, titleUI_, subTitleUI_;
	std::unique_ptr<Sprite> timerLeftUI_, timerRightUI_, bossObjectiveUI_;
	std::unique_ptr<Sprite> gameOverUI_, gameClearUI_, returnTitleUI_;
	std::unique_ptr<Sprite> bossHpBack_, bossHpFill_, dashGaugeBack_, dashGaugeFill_;
	std::array<Transform, 24> flightTransforms_;

	std::vector<Box> walls_;
	std::list<Enemy> enemies_;
	std::list<Shot> friendly_, hostile_;
	std::list<Sample> samples_;
	std::list<Flight> flights_;
	std::array<int, kColumns * kRows> paths_{};
	int goal_ = -1;

	Vec2 player_{0, -9}, aim_{0, 1}, dashDirection_{0, 1};
	Clock::time_point survivalDeadline_{};
	Clock::time_point nextSpawn_{};
	Clock::time_point nextBossWallSwitch_{};
	bool bossWallsHorizontal_ = true;
	float bossMovePhase_ = 0.0f;
	int secondsLeft_ = 60, spawnIndex_ = 0, bossPattern_ = 0;

	int room_ = 1, hp_ = kStartHp, maxHp_ = kStartHp, score_ = 0;
	static constexpr int kShotInterval = 11;
	int cooldown_ = 0;
	bool wasRightMouseDown_ = false;
	int dashFrames_ = 0, dashCooldown_ = 0, invulnerable_ = 0;
	int dodgeInvulnerableFrames_ = 0;
	enum class Scene { Title, Gameplay };
	Scene scene_ = Scene::Title;
	Clock::time_point titleStartedAt_{};
	float titlePatrolAngle_ = 0.0f;
	bool doorsOpen_ = false, won_ = false;
};
