#pragma once

#include "KamataEngine.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

/// <summary>
/// マップチップの種類
/// </summary>
enum class MapChipType {
	kBlank, // 空白
	kBlock, // ブロック
	kSlow,  // 泥・水場
};

/// <summary>
/// マップチップデータ
/// </summary>
struct MapChipData {
	std::vector<std::vector<MapChipType>> data;
};

/// <summary>
/// マップチップフィールド
/// </summary>
class MapChipField {

public:
	// インデックスの組
	struct IndexSet {
		uint32_t xIndex;
		uint32_t yIndex;
	};

	// 範囲矩形
	struct Rect {
		float left;
		float right;
		float bottom;
		float top;
	};

	// ブロックの個数
	static inline const uint32_t kNumBlockVertical = 36;
	static inline const uint32_t kNumBlockHorizontal = 48;

	/// <summary>
	/// マップチップデータをリセットする
	/// </summary>
	void ResetMapChipData();
	void UpdateFlowField(const KamataEngine::Vector3& target);
	std::optional<KamataEngine::Vector3> GetFlowWaypoint(const KamataEngine::Vector3& position, const KamataEngine::Vector3& target) const;
	bool IsFlowWalkable(const KamataEngine::Vector3& position) const;
	std::optional<float> RaycastBlocks(const KamataEngine::Vector3& start, const KamataEngine::Vector3& end) const;

	/// <summary>
	/// CSVファイルからマップチップデータを読み込む
	/// </summary>
	void LoadMapChipCsv(const std::string& filePath);

	/// <summary>
	/// 指定したマスのマップチップを取得
	/// </summary>
	MapChipType GetMapChipTypeByIndex(uint32_t xIndex, uint32_t yIndex);

	/// <summary>
	/// マップチップ番号から座標を取得する
	/// </summary>
	KamataEngine::Vector3 GetMapChipPositionByIndex(uint32_t xIndex, uint32_t yIndex);

	/// <summary>
	/// 座標からマップチップ番号を取得する
	/// </summary>
	IndexSet GetMapChipIndexSetByPosition(const KamataEngine::Vector3& position);

	/// <summary>
	/// 指定したマップチップの範囲を取得する
	/// </summary>
	Rect GetRectByIndex(uint32_t xIndex, uint32_t yIndex);

private:
	// 1ブロックのサイズ
	static inline const float kBlockWidth = 1.0f;
	static inline const float kBlockHeight = 1.0f;

	// マップチップデータ
	MapChipData mapChipData_;

static constexpr int kFlowWidth = static_cast<int>(kNumBlockHorizontal);
static constexpr int kFlowDepth = static_cast<int>(kNumBlockVertical);	int GetFlowIndex(const KamataEngine::Vector3& position) const;
	int GetFlowCost(int index) const;
	int flowGoal_ = -1;
	std::vector<int> flowNext_;
};
