#include "MapChipField.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <fstream>
#include <functional>
#include <limits>
#include <map>
#include <queue>
#include <sstream>
#include <utility>

namespace {

std::map<std::string, MapChipType> mapChipTable = {
    {"0",  MapChipType::kBlank},
    {"1",  MapChipType::kBlock},
    {"B0", MapChipType::kBlock},
    {"M0", MapChipType::kSlow },
    {"W0", MapChipType::kSlow },
};

} // namespace

void MapChipField::ResetMapChipData() {
	flowNext_.clear();
	flowGoal_ = -1;

	// マップチップデータをリセット
	mapChipData_.data.clear();

	// 縦方向の要素数を設定
	mapChipData_.data.resize(kNumBlockVertical);

	// 横方向の要素数を設定
	for (std::vector<MapChipType>& mapChipDataLine : mapChipData_.data) {

		mapChipDataLine.resize(kNumBlockHorizontal);
	}
}

void MapChipField::LoadMapChipCsv(const std::string& filePath) {

	// マップチップデータをリセット
	ResetMapChipData();

	// ファイルを開く
	std::ifstream file;
	file.open(filePath);
	assert(file.is_open());

	// マップチップCSV
	std::stringstream mapChipCsv;

	// ファイルの内容を文字列ストリームにコピー
	mapChipCsv << file.rdbuf();

	// ファイルを閉じる
	file.close();

	// CSVからマップチップデータを読み込む
	for (uint32_t i = 0; i < kNumBlockVertical; ++i) {

		std::string line;
		std::getline(mapChipCsv, line);
		if (!line.empty() && line.back() == '\r') {
			line.pop_back();
		}

		// 1行分の文字列をストリームに変換
		std::istringstream lineStream(line);

		for (uint32_t j = 0; j < kNumBlockHorizontal; ++j) {

			std::string word;
			std::getline(lineStream, word, ',');

			if (mapChipTable.contains(word)) {

				mapChipData_.data[i][j] = mapChipTable[word];
			}
		}
	}
}

MapChipType MapChipField::GetMapChipTypeByIndex(uint32_t xIndex, uint32_t yIndex) {

	// マップの範囲外は空白として扱う
	if (yIndex >= mapChipData_.data.size() || xIndex >= mapChipData_.data[yIndex].size()) {
		return MapChipType::kBlank;
	}

	return mapChipData_.data[yIndex][xIndex];
}

KamataEngine::Vector3 MapChipField::GetMapChipPositionByIndex(uint32_t xIndex, uint32_t yIndex) {

	KamataEngine::Vector3 position = {};

	position.x = kBlockWidth * xIndex;

	position.y = kBlockHeight * (static_cast<float>(kNumBlockVertical - 1) - static_cast<float>(yIndex));

	position.z = 0.0f;

	return position;
}

MapChipField::IndexSet MapChipField::GetMapChipIndexSetByPosition(const KamataEngine::Vector3& position) {

	const float column = std::floor((position.x + kBlockWidth / 2.0f) / kBlockWidth);
	const float rowFromBottom = std::floor((position.y + kBlockHeight / 2.0f) / kBlockHeight);
	IndexSet indexSet{kNumBlockHorizontal, kNumBlockVertical};
	if (column >= 0.0f && column < static_cast<float>(kNumBlockHorizontal)) {
		indexSet.xIndex = static_cast<uint32_t>(column);
	}
	if (rowFromBottom >= 0.0f && rowFromBottom < static_cast<float>(kNumBlockVertical)) {
		indexSet.yIndex = kNumBlockVertical - 1 - static_cast<uint32_t>(rowFromBottom);
	}
	return indexSet;
}

MapChipField::Rect MapChipField::GetRectByIndex(uint32_t xIndex, uint32_t yIndex) {

	// 指定ブロックの中心座標を取得する
	KamataEngine::Vector3 center = GetMapChipPositionByIndex(xIndex, yIndex);

	Rect rect;

	rect.left = center.x - kBlockWidth / 2.0f;

	rect.right = center.x + kBlockWidth / 2.0f;

	rect.bottom = center.y - kBlockHeight / 2.0f;

	rect.top = center.y + kBlockHeight / 2.0f;

	return rect;
}

std::optional<float> MapChipField::RaycastBlocks(const KamataEngine::Vector3& start, const KamataEngine::Vector3& end) const {
	// ブロック中心を整数座標からセルの中央へ移す。
	const std::array<double, 3> origin{start.x / kBlockWidth + 0.5, start.y / kBlockHeight + 0.5, start.z + 0.5};
	const std::array<double, 3> finish{end.x / kBlockWidth + 0.5, end.y / kBlockHeight + 0.5, end.z + 0.5};
	const std::array<int, 3> size{static_cast<int>(kNumBlockHorizontal), static_cast<int>(kNumBlockVertical), 1};
	std::array<double, 3> delta{};
	std::array<double, 3> next{};
	std::array<int, 3> boundary{};
	std::array<int, 3> step{};
	constexpr double infinity = std::numeric_limits<double>::infinity();
	constexpr double epsilon = 1e-9;

	for (int axis = 0; axis < 3; ++axis) {
		if (!std::isfinite(origin[axis]) || !std::isfinite(finish[axis])) {
			return std::nullopt;
		}
		delta[axis] = finish[axis] - origin[axis];
		next[axis] = infinity;
		if (delta[axis] > 0.0 && origin[axis] < size[axis]) {
			step[axis] = 1;
			boundary[axis] = static_cast<int>(std::clamp(std::floor(origin[axis]) + 1.0, 0.0, static_cast<double>(size[axis])));
		} else if (delta[axis] < 0.0 && origin[axis] > 0.0) {
			step[axis] = -1;
			boundary[axis] = static_cast<int>(std::clamp(std::ceil(origin[axis]) - 1.0, 0.0, static_cast<double>(size[axis])));
		}
		if (step[axis] != 0) {
			next[axis] = (boundary[axis] - origin[axis]) / delta[axis];
		}
	}

	const auto touchesWall = [&](double t) {
		std::array<int, 3> low{};
		std::array<int, 3> high{};
		for (int axis = 0; axis < 3; ++axis) {
			const double coord = origin[axis] + delta[axis] * t;
			if (coord < -epsilon || coord > size[axis] + epsilon) {
				return false;
			}
			// 境界に触れたときは両側のセルを調べる。
			low[axis] = (std::max)(0, static_cast<int>(std::ceil(coord - epsilon)) - 1);
			high[axis] = (std::min)(size[axis] - 1, static_cast<int>(std::floor(coord + epsilon)));
		}
		for (int y = low[1]; y <= high[1]; ++y) {
			const auto row = kNumBlockVertical - 1 - static_cast<uint32_t>(y);
			if (row >= mapChipData_.data.size()) {
				continue;
			}
			for (int x = low[0]; x <= high[0]; ++x) {
				const auto column = static_cast<uint32_t>(x);
				if (column < mapChipData_.data[row].size() && mapChipData_.data[row][column] == MapChipType::kBlock) {
					return true;
				}
			}
		}
		return false;
	};

	if (touchesWall(0.0)) {
		return 0.0f;
	}

	for (;;) {
		const double t = (std::min)({next[0], next[1], next[2]});
		if (t > 1.0) {
			return std::nullopt;
		}
		if (touchesWall(t)) {
			return static_cast<float>(t);
		}
		for (int axis = 0; axis < 3; ++axis) {
			if (next[axis] == t) {
				boundary[axis] += step[axis];
				next[axis] = boundary[axis] < 0 || boundary[axis] > size[axis] ? infinity : (boundary[axis] - origin[axis]) / delta[axis];
			}
		}
	}
}

int MapChipField::GetFlowIndex(const KamataEngine::Vector3& position) const {
	const float x = std::floor(position.x / kBlockWidth + 0.5f) + kFlowPadding;
	const float z = std::floor(position.z + 0.5f) + kFlowPadding;
	if (!(x >= 0 && x < kFlowWidth && z >= 0 && z < kFlowDepth)) {
		return -1;
	}
	return static_cast<int>(z) * kFlowWidth + static_cast<int>(x);
}

int MapChipField::GetFlowCost(int index) const {
	if (index < 0 || index >= kFlowWidth * kFlowDepth) {
		return 0;
	}

	const int x = index % kFlowWidth - kFlowPadding;
	const int z = index / kFlowWidth - kFlowPadding;
	if (z != 0 || x < 0 || flowRow_ < 0 || static_cast<std::size_t>(flowRow_) >= mapChipData_.data.size()) {
		return 1;
	}

	const auto& row = mapChipData_.data[flowRow_];
	if (static_cast<std::size_t>(x) >= row.size()) {
		return 1;
	}
	switch (row[x]) {
	case MapChipType::kBlock:
		return 0;
	case MapChipType::kSlow:
		return 3;
	default:
		return 1;
	}
}

bool MapChipField::IsFlowWalkable(const KamataEngine::Vector3& position) const { return GetFlowCost(GetFlowIndex(position)) > 0; }

void MapChipField::UpdateFlowField(const KamataEngine::Vector3& target, float height) {
	// 横スクロール用CSVから、敵の高さと重なる1行をXZ上の障害物にする。
	const int row = static_cast<int>(kNumBlockVertical) - 1 - static_cast<int>(std::floor(height / kBlockHeight + 0.5f));
	const bool sameHeight = !flowNext_.empty() && flowHeight_ == height;
	flowHeight_ = height;
	flowRow_ = row;
	int goal = GetFlowIndex(target);

	// ジャンプなどで壁の真上に来た場合は、隣の通路を目標にする。
	if (goal >= 0 && GetFlowCost(goal) == 0) {
		const int adjacent = goal + kFlowWidth;
		goal = GetFlowCost(adjacent) > 0 ? adjacent : -1;
	}
	if (sameHeight && goal == flowGoal_) {
		return;
	}

	flowGoal_ = goal;
	flowNext_.assign(kFlowWidth * kFlowDepth, -1);
	if (goal < 0) {
		return;
	}

	constexpr int infinite = kFlowWidth * kFlowDepth * 3 + 1;
	std::vector<int> distance(flowNext_.size(), infinite);
	using Node = std::pair<int, int>; // 累積コスト、セル番号
	std::priority_queue<Node, std::vector<Node>, std::greater<Node>> open;
	distance[goal] = 0;
	flowNext_[goal] = goal;
	open.emplace(0, goal);

	// 通常マスだけならBFSと同じ最短歩数。泥や水場は通過コスト3。
	constexpr int offsets[4][2] = {
	    {1,  0 },
        {-1, 0 },
        {0,  1 },
        {0,  -1}
    };
	while (!open.empty()) {
		const auto [cost, current] = open.top();
		open.pop();
		if (cost != distance[current]) {
			continue;
		}

		const int x = current % kFlowWidth;
		const int z = current / kFlowWidth;
		// 逆向き探索なので、敵が隣セルから current に入るコストを足す。
		const int newCost = cost + GetFlowCost(current);
		for (const auto& offset : offsets) {
			const int nx = x + offset[0];
			const int nz = z + offset[1];
			if (nx < 0 || nx >= kFlowWidth || nz < 0 || nz >= kFlowDepth) {
				continue;
			}

			const int neighbor = nz * kFlowWidth + nx;
			if (GetFlowCost(neighbor) > 0 && newCost < distance[neighbor]) {
				distance[neighbor] = newCost;
				flowNext_[neighbor] = current;
				open.emplace(newCost, neighbor);
			}
		}
	}

	// 最適経路上の直角2ステップは、角の両側が通常床なら斜めに短縮する。
	const auto cardinalNext = flowNext_;
	for (int cell = 0; cell < kFlowWidth * kFlowDepth; ++cell) {
		const int first = cardinalNext[cell];
		if (first < 0 || first == cell) {
			continue;
		}
		const int second = cardinalNext[first];
		if (second < 0 || second % kFlowWidth == cell % kFlowWidth || second / kFlowWidth == cell / kFlowWidth) {
			continue;
		}

		const int alternate = cell + second - first;
		if (GetFlowCost(first) == 1 && GetFlowCost(alternate) == 1 && GetFlowCost(second) == 1) {
			flowNext_[cell] = second;
		}
	}
}

std::optional<KamataEngine::Vector3> MapChipField::GetFlowWaypoint(const KamataEngine::Vector3& position, const KamataEngine::Vector3& target) const {
	const int cell = GetFlowIndex(position);
	if (cell < 0 || flowNext_.empty() || flowNext_[cell] < 0) {
		return std::nullopt;
	}

	const auto center = [&](int index) {
		return KamataEngine::Vector3{
		    (index % kFlowWidth - kFlowPadding) * kBlockWidth,
		    position.y,
		    static_cast<float>(index / kFlowWidth - kFlowPadding),
		};
	};
	if (cell == flowGoal_) {
		return GetFlowIndex(target) == flowGoal_ ? KamataEngine::Vector3{target.x, position.y, target.z} : center(cell);
	}

	// セルの中央から曲がることで、壁の角をかすめないようにする。
	const auto currentCenter = center(cell);
	if (std::hypot(position.x - currentCenter.x, position.z - currentCenter.z) > 0.001f) {
		return currentCenter;
	}
	return center(flowNext_[cell]);
}
