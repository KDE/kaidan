// SPDX-FileCopyrightText: 2026 Linus Jahn <lnj@kaidan.im>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

import im.kaidan.kaidan

/**
 * Images and videos of a message arranged as tiles in a balanced shape for any number of media and
 * combination of aspect ratios.
 */
ColumnLayout {
	id: root

	property var files
	property Item message
	property real minimumWidth
	property real maximumWidth
	property real maximumHeight
	property real topRadius: roundedCornersRadius
	property real bottomRadius: roundedCornersRadius
	property real tileSpacing: Math.max(1, Math.round(Kirigami.Units.smallSpacing / 2))
	readonly property int maximumGroupSize: 10
	readonly property var albumLayout: calculateAlbumLayout()
	readonly property var describedFiles: files.filter(file => file.description)
	property var _previewAspectRatios: ({})

	signal openMediaViewerRequested(fileId: string)

	spacing: Kirigami.Units.smallSpacing

	Item {
		id: tileArea
		implicitWidth: root.albumLayout.width
		implicitHeight: root.albumLayout.height
		layer.enabled: GraphicsInfo.api !== GraphicsInfo.Software
		layer.effect: Kirigami.ShadowedTexture {
			color: "transparent"
			corners {
				topLeftRadius: root.topRadius
				topRightRadius: root.topRadius
				bottomLeftRadius: root.bottomRadius
				bottomRightRadius: root.bottomRadius
			}
		}

		Repeater {
			model: root.files.length

			MediaAlbumTile {
				required property int index
				readonly property var geometry: root.albumLayout.tiles[index]

				file: root.files[index]
				message: root.message
				x: geometry.x
				y: geometry.y
				width: geometry.width
				height: geometry.height
				onOpenMediaViewerRequested: root.openMediaViewerRequested(file.fileId)
				onPreviewAspectRatioDetermined: (aspectRatio) => root._storePreviewAspectRatio(file.fileId, aspectRatio)
			}
		}
	}

	Repeater {
		model: root.describedFiles

		FormattedTextEdit {
			required property var modelData

			text: modelData.description
			color: Kirigami.Theme.disabledTextColor
			leftPadding: root.message.bubblePadding
			rightPadding: leftPadding
			Layout.maximumWidth: tileArea.implicitWidth
		}
	}

	function calculateAlbumLayout() {
		const aspectRatios = files.map(aspectRatio)

		if (!aspectRatios.length || maximumWidth <= 0) {
			return { width: 0, height: 0, tiles: [] }
		}

		if (aspectRatios.length > maximumGroupSize) {
			return arrangeTiles(aspectRatios, Math.round(maximumWidth))
		}

		// The arrangement for the maximum width is scaled down to fit into the maximum height.
		const unlimitedLayout = arrangeTiles(aspectRatios, maximumWidth)
		const fittingWidth = Math.min(maximumWidth, maximumWidth * maximumHeight / unlimitedLayout.height)
		const width = Math.round(Math.min(maximumWidth, Math.max(fittingWidth, minimumWidth, Kirigami.Units.gridUnit * 8)))
		const albumLayout = arrangeTiles(aspectRatios, width)

		if (albumLayout.height > maximumHeight) {
			squeezeVertically(albumLayout, Math.round(maximumHeight))
		}

		return albumLayout
	}

	function aspectRatio(file) {
		const dimensions = file.dimensions

		if (dimensions.width > 0 && dimensions.height > 0) {
			return dimensions.width / dimensions.height
		}

		return _previewAspectRatios[file.fileId] ?? 1
	}

	function arrangeTiles(aspectRatios, width) {
		const groupCount = Math.ceil(aspectRatios.length / maximumGroupSize)
		const tiles = []
		let height = 0

		for (let i = 0; i < groupCount; i++) {
			const start = Math.round(i * aspectRatios.length / groupCount)
			const end = Math.round((i + 1) * aspectRatios.length / groupCount)
			const group = arrangeGroup(aspectRatios.slice(start, end), width)

			if (i > 0) {
				height += tileSpacing
			}

			for (const tile of group.tiles) {
				tile.y += height
				tiles.push(tile)
			}

			height += group.height
		}

		return { width: width, height: height, tiles: tiles }
	}

	/**
	 * Rates all arrangements in rows and, for three or four tiles, the one with the first tile as a
	 * column on the left side and returns the best one.
	 */
	function arrangeGroup(aspectRatios, width) {
		const count = aspectRatios.length

		if (count === 1) {
			const height = Math.round(width / clamp(aspectRatios[0], 0.4, 3))
			return { height: height, tiles: [{ x: 0, y: 0, width: width, height: height }] }
		}

		const ratios = aspectRatios.map(ratio => clamp(ratio, 0.5, 2.5))
		const targetHeight = width * (count <= 4 ? 1 : 1.2)
		let best = null

		const consider = (arrangement, rowCounts) => {
			const score = rateArrangement(arrangement, rowCounts, width, targetHeight)

			if (!best || score < best.score) {
				best = { score: score, arrangement: arrangement }
			}
		}

		for (const rowCounts of rowCompositions(count, Math.min(count, 4))) {
			consider(arrangeRows(ratios, rowCounts, width), rowCounts)
		}

		if (count === 3 || count === 4) {
			const arrangement = arrangeLeftColumn(ratios, width)

			if (arrangement) {
				consider(arrangement, [])
			}
		}

		return best.arrangement
	}

	/**
	 * Returns a score that is the lower the better the arrangement looks.
	 */
	function rateArrangement(arrangement, rowCounts, width, targetHeight) {
		const penalized = (score, offset) => score * 1.5 + offset
		const tileArea = tile => tile.width * tile.height
		const smallestTileHeight = Math.min(...arrangement.tiles.map(tile => tile.height))
		const smallestTileWidth = Math.min(...arrangement.tiles.map(tile => tile.width))
		const largestTileArea = Math.max(...arrangement.tiles.map(tileArea))

		let score = Math.abs(arrangement.height - targetHeight) / targetHeight

		if (smallestTileHeight < width / 5) {
			score = penalized(score, 0.1)
		}

		if (smallestTileWidth < width / 5) {
			score = penalized(score, 0.1)
		}

		for (let i = 1; i < rowCounts.length; i++) {
			const previousRowHasSmallerTiles = rowCounts[i - 1] > rowCounts[i]

			if (previousRowHasSmallerTiles) {
				score = penalized(score, 0.15)
			}
		}

		if (tileArea(arrangement.tiles[0]) < 0.9 * largestTileArea) {
			score += 0.1
		}

		return score
	}

	/**
	 * Returns all possibilities to split count tiles into rows of at most maximumRowCount tiles.
	 */
	function rowCompositions(count, maximumRowCount) {
		if (count === 0) {
			return [[]]
		}

		const compositions = []

		for (let rowCount = 1; rowCount <= Math.min(count, maximumRowCount); rowCount++) {
			for (const rest of rowCompositions(count - rowCount, maximumRowCount)) {
				compositions.push([rowCount].concat(rest))
			}
		}

		return compositions
	}

	function arrangeRows(ratios, rowCounts, width) {
		const tiles = []
		let y = 0
		let index = 0

		for (const rowCount of rowCounts) {
			const rowRatios = ratios.slice(index, index + rowCount)
			const height = Math.round((width - tileSpacing * (rowCount - 1)) / sum(rowRatios))

			for (const part of distribute(rowRatios, width)) {
				tiles.push({ x: part.position, y: y, width: part.length, height: height })
			}

			y += height + tileSpacing
			index += rowCount
		}

		return { height: y - tileSpacing, tiles: tiles }
	}

	/**
	 * Arranges the first tile on the left side and the other tiles stacked on the right side.
	 *
	 * Returns null if one of the columns would be too narrow.
	 */
	function arrangeLeftColumn(ratios, width) {
		const leftRatio = ratios[0]
		const rightRatios = ratios.slice(1)
		const rightSpacing = tileSpacing * (rightRatios.length - 1)

		// Solution for both columns having the same height:
		// leftWidth / leftRatio = rightWidth * sum(1 / rightRatio) + rightSpacing
		// leftWidth + tileSpacing + rightWidth = width
		const rightWidth = Math.round((width - tileSpacing - leftRatio * rightSpacing) / (leftRatio * sum(rightRatios.map(ratio => 1 / ratio)) + 1))
		const leftWidth = width - tileSpacing - rightWidth

		if (rightWidth < width / 4 || leftWidth < width / 3) {
			return null
		}

		const height = Math.round(leftWidth / leftRatio)
		const tiles = [{ x: 0, y: 0, width: leftWidth, height: height }]

		for (const part of distribute(rightRatios.map(ratio => 1 / ratio), height)) {
			tiles.push({ x: leftWidth + tileSpacing, y: part.position, width: rightWidth, height: part.length })
		}

		return { height: height, tiles: tiles }
	}

	/**
	 * Splits a length into whole pixel parts proportional to ratios and separated by tileSpacing.
	 */
	function distribute(ratios, length) {
		const availableLength = length - tileSpacing * (ratios.length - 1)
		const ratioSum = sum(ratios)
		const parts = []
		let position = 0

		for (let i = 0; i < ratios.length; i++) {
			const isLastPart = i === ratios.length - 1
			const partLength = isLastPart ? length - position : Math.round(availableLength * ratios[i] / ratioSum)
			parts.push({ position: position, length: partLength })
			position += partLength + tileSpacing
		}

		return parts
	}

	function squeezeVertically(albumLayout, height) {
		const factor = height / albumLayout.height

		for (const tile of albumLayout.tiles) {
			const bottom = Math.round((tile.y + tile.height) * factor)
			tile.y = Math.round(tile.y * factor)
			tile.height = bottom - tile.y
		}

		albumLayout.height = height
	}

	function sum(values) {
		return values.reduce((total, value) => total + value, 0)
	}

	function clamp(value, minimum, maximum) {
		return Math.min(Math.max(value, minimum), maximum)
	}

	function _storePreviewAspectRatio(fileId, aspectRatio) {
		const storedAspectRatio = _previewAspectRatios[fileId]

		if (!storedAspectRatio || Math.abs(storedAspectRatio - aspectRatio) > 0.01) {
			// A new object is needed to update albumLayout.
			_previewAspectRatios = Object.assign({}, _previewAspectRatios, { [fileId]: aspectRatio })
		}
	}
}
