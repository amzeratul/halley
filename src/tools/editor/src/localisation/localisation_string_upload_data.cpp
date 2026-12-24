#include "localisation_string_upload_data.h"

using namespace Halley;

void LocStringUploadChunkData::Entry::makeDiff()
{
	StringDiffOptions options;
	options.collapseSmall = true;
	options.makeWhitespaceVisible = true;
	options.mergeAdjacentAddsAndRemoves = true;

	Vector<StringDiffEntry> diff;
	if (type == LocStringUploadEntryType::Modified) {
		diff = StringDiff::makeWordDiff(*remoteValue, value);
	} else if (type == LocStringUploadEntryType::Added) {
		diff = StringDiff::makeWordDiff("", value);
	} else if (type == LocStringUploadEntryType::Removed) {
		diff = StringDiff::makeWordDiff(*remoteValue, "");
	} else {
		diff = StringDiff::makeWordDiff(value, value);
	}

	valueDiff = DiffEntry();
	for (auto& d: diff) {
		valueDiff->changeTypes += std::pair(d.type, String::getUTF32Len(valueDiff->str));
		valueDiff->str += d.str;
	}
}

LocStringUploadChunkData::LocStringUploadChunkData(const LocOriginalDataChunk& chunk, const LocOriginalDataChunk* remote)
{
	chunkId = chunk.name;

	HashMap<String, const LocalisationDataEntry*> myEntries;
	HashMap<String, const LocalisationDataEntry*> remoteEntries;
	HashMap<String, Vector<const LocalisationDataEntry*>> remoteValues;
	HashSet<String> remotesModifiedOrDeleted;
	HashSet<String> renamedKeys;

	if (remote) {
		const auto n = remote->getNumEntries();
		for (size_t i = 0; i < n; ++i) {
			const auto& e = remote->getEntry(i);
			remoteEntries[e.getKey()] = &e;
			remoteValues[e.getValue()] += &e;
		}
	}

	// Classify current strings as added, modified, renamed, or no-op
	const auto n = chunk.getNumEntries();
	for (size_t i = 0; i < n; ++i) {
		const auto& e = chunk.getEntry(i);
		myEntries[e.getKey()] = &e;

		std::optional<String> remoteValue;
		LocStringUploadEntryType type = LocStringUploadEntryType::Added;
		if (remote) {
			if (const auto* remoteEntry = remoteEntries.value_or(e.getKey(), nullptr)) {
				type = e.getValue() == remoteEntry->getValue() ? LocStringUploadEntryType::Noop : LocStringUploadEntryType::Modified;
				remoteValue = remoteEntry->getValue();
			} else {
				type = LocStringUploadEntryType::Added;
			}

			if (type == LocStringUploadEntryType::Modified) {
				remotesModifiedOrDeleted.insert(e.getKey());
			}
		}
		
		entries += Entry{ e.getKey(), e.getValue(), std::move(remoteValue), std::nullopt, std::nullopt, type, true };
	}
	
	if (remote) {
		const auto n = remote->getNumEntries();

		// Removed strings happens in two passes due to renames
		// Check which strings have been removed, but don't create entries
		for (size_t i = 0; i < n; ++i) {
			const auto& e = remote->getEntry(i);
			if (!myEntries.contains(e.getKey())) {
				remotesModifiedOrDeleted.insert(e.getKey());
			}
		}

		// Process renames
		for (auto& entry: entries) {
			if (entry.type == LocStringUploadEntryType::Added || entry.type == LocStringUploadEntryType::Modified) {
				const auto iter = remoteValues.find(entry.value);
				if (iter != remoteValues.end()) {
					for (auto* remoteEntry: iter->second) {
						if (remotesModifiedOrDeleted.contains(remoteEntry->getKey())) {
							entry.type = LocStringUploadEntryType::Renamed;
							entry.oldKey = remoteEntry->getKey();
							entry.remoteValue = remoteEntry->getValue();
							renamedKeys.insert(remoteEntry->getKey());
							break;
						}
					}
				}
			}
		}

		// Second phase, actually generate the deletes
		for (size_t i = 0; i < n; ++i) {
			const auto& e = remote->getEntry(i);
			if (!myEntries.contains(e.getKey()) && !renamedKeys.contains(e.getKey())) {
				entries += Entry { e.getKey(), "", e.getValue(), std::nullopt, std::nullopt, LocStringUploadEntryType::Removed, true };
			}
		}
	}
}

ConfigNode LocStringUploadChunkData::toConfigNode() const
{
	ConfigNode keys;
	ConfigNode values;
	ConfigNode keyRenames;
	ConfigNode keyMinorRevisions;

	bool hasSend = false;

	using enum LocStringUploadEntryType;

	for (const auto& entry: entries) {
		if (entry.send) {
			if (entry.type == Noop) {
				keys.push_back(ConfigNode(entry.key));
				values.push_back({});
			} else {
				hasSend = true;
				if (entry.type == Added || entry.type == Modified) {
					keys.push_back(ConfigNode(entry.key));
					values.push_back(ConfigNode(entry.value));
					if (entry.type == Modified && entry.minorRevision) {
						keyMinorRevisions.push_back(ConfigNode(entry.key));
					}
				} else if (entry.type == Renamed) {
					keys.push_back(ConfigNode(entry.key));
					values.push_back({});
					keyRenames.push_back(ConfigNode(std::pair(*entry.oldKey, entry.key)));
				}
			}
		} else if (entry.remoteValue) {
			keys.push_back(ConfigNode(entry.key));
			values.push_back({});
		}
	}

	// Don't send this chunk at all if all its keys are untagged to send
	if (!hasSend) {
		return {};
	}

	ConfigNode result;
	result["chunkId"] = chunkId;
	result["keys"] = std::move(keys);
	result["values"] = std::move(values);
	result["keyRenames"] = std::move(keyRenames);
	result["keyMinorRevisions"] = std::move(keyMinorRevisions);
	return result;
}

void LocStringUploadChunkData::makeDiff()
{
	for (auto& e: entries) {
		e.makeDiff();
	}
}

LocStringUploadData::LocStringUploadData(const LocOriginalData& origData, const LocOriginalData& curRemoteData)
{
	generate(origData, curRemoteData);
}

void LocStringUploadData::generate(const LocOriginalData& origData, const LocOriginalData& curRemoteData)
{
	HashSet<String> existingChunks;
	for (const auto& chunk: origData.getChunks()) {
		existingChunks.insert(chunk.name);
		if (auto* remote = curRemoteData.tryGetChunk(chunk.name)) {
			// Exists in remote, send if changed
			if (chunk.hasKeyValueChanges(*remote)) {
				chunks.push_back(LocStringUploadChunkData(chunk, remote));
			}
		} else {
			// Doesn't exist in remote, send unless it's empty
			if (chunk.getNumEntries() > 0) {
				chunks.push_back(LocStringUploadChunkData(chunk));
			}
		}
	}

	// Remove stale chunks
	for (const auto& remote: curRemoteData.getChunks()) {
		if (!existingChunks.contains(remote.name)) {
			auto emptyData = LocOriginalDataChunk(remote.name, remote.category, {});
			chunks.push_back(LocStringUploadChunkData(emptyData, &remote));
		}
	}
}

ConfigNode LocStringUploadData::toConfigNode() const
{
	ConfigNode result;
	result["chunks"] = chunks;

	std_ex::erase_if(result["chunks"].asSequence(), [] (const ConfigNode& e) {
		return e.getType() == ConfigNodeType::Undefined;
	});

	return result;
}

const Vector<LocStringUploadChunkData>& LocStringUploadData::getChunks() const
{
	return chunks;
}

Vector<LocStringUploadChunkData>& LocStringUploadData::getChunks()
{
	return chunks;
}

void LocStringUploadData::makeDiff()
{
	for (auto& c: chunks) {
		c.makeDiff();
	}
}
