#include <system/vnt_file_utils.h>
#include <system/vnt_string_utils.h>

#ifdef _WIN32
#include <windows.h>
#endif

__NVT_BEGIN

bool FileSytem::is_exits(const std::string& path)
{
	return false;
}

bool FileSytem::create_folder(const std::string& utf8_path)
{
#ifdef _WIN32
	std::wstring wpath = utf8_to_utf16(utf8_path);
	return CreateDirectoryW(wpath.c_str(), NULL) != 0;
#else
	return mkdir(utf8_path.c_str(), 0755) == 0;
#endif
}

bool FileSytem::create_recursive_folder(const std::string& utf8_path)
{
	if (utf8_path.empty())
		return false;

#ifdef _WIN32
	auto wpath = utf8_to_utf16(utf8_path);

	std::wstring current;

	for (size_t i = 0; i < wpath.length(); ++i)
	{
		current += wpath[i];

		if (wpath[i] == L'\\' || wpath[i] == L'/')
		{
			if (current.length() > 3)
				CreateDirectoryW(current.c_str(), nullptr);
		}
	}

	CreateDirectoryW(current.c_str(), nullptr);

	DWORD attr = GetFileAttributesW(current.c_str());
	return (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY));
#else
	std::string current;

	if (path[0] == '/')
		current = "/";

	for (size_t i = (path[0] == '/' ? 1 : 0); i < path.size(); ++i)
	{
		current += path[i];

		if (path[i] == '/')
		{
			if (mkdir(current.c_str(), 0755) != 0 &&
				errno != EEXIST)
			{
				return false;
			}
		}
	}

	if (mkdir(current.c_str(), 0755) != 0 &&
		errno != EEXIST)
	{
		return false;
	}

	return true;
#endif
}


std::vector<std::string> FileSytem::get_list_file(const std::string& utf8_path)
{
	return std::vector<std::string>();
}

__NVT_END