#include "MapChipField.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <fstream>
#include <limits>
#include <map>
#include <sstream>

namespace {

std::map<std::string, MapChipType> mapChipTable = {
    {"0",  MapChipType::kBlank},
    {"1",  MapChipType::kBlock},
    {"B0", MapChipType::kBlock},
};

} // namespace

void MapChipField::ResetMapChipData() {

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
