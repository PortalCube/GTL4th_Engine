#pragma once

#include <string>

template <typename T>
class Resource
{
protected:
	T m_data;
	std::string m_key;
	std::string m_path;

public:
	Resource(T data, std::string_view key, std::string_view path)
		: m_data{ data }
		, m_key{ key }
		, m_path{ path }
	{
	}

	T GetData() const { return m_data; }
	std::string_view GetKey() const { return m_key; }
	std::string_view GetPath() const { return m_path; }
};