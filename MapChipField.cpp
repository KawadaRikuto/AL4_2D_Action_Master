#include "MapChipField.h"

#include <cassert>
#include <cmath>
#include <fstream>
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
