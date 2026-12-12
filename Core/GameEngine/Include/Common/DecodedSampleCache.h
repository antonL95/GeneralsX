#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <unordered_map>

template <typename Pcm>
class DecodedSampleCache
{
public:
	static constexpr std::size_t CAP_BYTES = std::size_t(512) << 20;

	std::shared_ptr<const Pcm> find(const std::string &file) const
	{
		const auto found = m_entries.find(file);
		return found == m_entries.end() ? nullptr : found->second;
	}

	bool insert(const std::string &file, std::shared_ptr<const Pcm> pcm)
	{
		if (!pcm || m_entries.find(file) != m_entries.end())
			return false;
		const std::size_t size = pcm->bytes.size();
		if (m_bytes + size > CAP_BYTES)
			return false;
		m_bytes += size;
		m_entries.emplace(file, std::move(pcm));
		return true;
	}

	void clear()
	{
		m_entries.clear();
		m_bytes = 0;
	}

	std::size_t bytes() const { return m_bytes; }

private:
	std::unordered_map<std::string, std::shared_ptr<const Pcm>> m_entries;
	std::size_t m_bytes = 0;
};

template <typename Pcm, typename Decode>
std::shared_ptr<const Pcm> decodeThroughCache(DecodedSampleCache<Pcm> &cache, const std::string &file, bool cacheable, Decode &&decode)
{
	if (cacheable)
		if (auto hit = cache.find(file))
			return hit;
	auto pcm = std::make_shared<Pcm>();
	if (!decode(*pcm))
		return nullptr;
	if (cacheable)
		cache.insert(file, pcm);
	return pcm;
}
