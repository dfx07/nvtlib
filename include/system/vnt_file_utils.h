#ifndef VNT_FILE_UTILS_H
#define VNT_FILE_UTILS_H


#include <core/export.h>

#include <cstddef>
#include <vector>
#include <string>

__NVT_BEGIN



class VNTLIB_API FileSytem
{
public:
	enum class TextEncoding
	{
		ASCII = 0,
		Utf8,
		Utf8Bom,
		Utf16Le,
		Utf16Be
	};

public:
	// Check if a file or directory exists at the specified path.
	static bool is_exits(const std::string& path);

	// Create a folder at the specified path. Returns true if successful or if the folder already exists.
	static bool create_folder(const std::string& utf8_path);

	// Create a folder and all its parent directories at the specified path. Returns true if successful or if the folder already exists.
	static bool create_recursive_folder(const std::string& utf8_path);

	// Get a list of files in the specified directory. Returns an empty vector if the directory does not exist or is not accessible.
	static std::vector<std::string> get_list_file(const std::string& utf8_path);

	// Detect the text encoding (UTF-8, UTF-8 with BOM, UTF-16 LE, UTF-16 BE) of a buffer.
	static TextEncoding detect_encoding(const std::string& buffer);
	static TextEncoding detect_encoding(const char* data, size_t size);
};

__NVT_END

#endif // VNT_FILE_UTILS_H