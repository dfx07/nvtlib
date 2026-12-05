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

namespace
{
	// Validate that the byte sequence is strictly well-formed UTF-8 without null bytes.
	bool is_valid_utf8(const unsigned char* bytes, size_t size)
	{
		size_t i = 0;
		while (i < size)
		{
			unsigned char c = bytes[i];

			if (c == 0x00)
			{
				// Null bytes indicate binary or UTF-16 data rather than plain UTF-8 text.
				return false;
			}
			else if (c <= 0x7F)
			{
				++i;
			}
			else if (c >= 0xC2 && c <= 0xDF)
			{
				if (i + 1 >= size)
					return false;
				if ((bytes[i + 1] & 0xC0) != 0x80)
					return false;
				i += 2;
			}
			else if (c >= 0xE0 && c <= 0xEF)
			{
				if (i + 2 >= size)
					return false;
				unsigned char c1 = bytes[i + 1];
				unsigned char c2 = bytes[i + 2];

				// Reject overlong encodings (0xE0) and UTF-16 surrogate halves (0xED).
				if (c == 0xE0 && (c1 < 0xA0 || c1 > 0xBF))
					return false;
				if (c == 0xED && (c1 < 0x80 || c1 > 0x9F))
					return false;
				if (c != 0xE0 && c != 0xED && (c1 & 0xC0) != 0x80)
					return false;
				if ((c2 & 0xC0) != 0x80)
					return false;

				i += 3;
			}
			else if (c >= 0xF0 && c <= 0xF4)
			{
				if (i + 3 >= size)
					return false;
				unsigned char c1 = bytes[i + 1];
				unsigned char c2 = bytes[i + 2];
				unsigned char c3 = bytes[i + 3];

				// Reject overlong encodings (0xF0) and code points above U+10FFFF (0xF4).
				if (c == 0xF0 && (c1 < 0x90 || c1 > 0xBF))
					return false;
				if (c == 0xF4 && (c1 < 0x80 || c1 > 0x8F))
					return false;
				if (c != 0xF0 && c != 0xF4 && (c1 & 0xC0) != 0x80)
					return false;
				if ((c2 & 0xC0) != 0x80 || (c3 & 0xC0) != 0x80)
					return false;

				i += 4;
			}
			else
			{
				return false;
			}
		}

		return true;
	}

	// Heuristic to detect BOM-less UTF-16 by checking null-byte distribution in even/odd positions.
	TextEncoding detect_utf16_without_bom(const unsigned char* bytes, size_t size)
	{
		if (size < 2 || (size % 2) != 0)
			return TextEncoding::ASCII;

		size_t even_zeros = 0;
		size_t odd_zeros = 0;

		for (size_t i = 0; i < size; i += 2)
		{
			if (bytes[i] == 0x00)
				++even_zeros;
			if (bytes[i + 1] == 0x00)
				++odd_zeros;
		}

		// In UTF-16 LE, ASCII/Latin characters have 0x00 in the high (odd) byte.
		if (odd_zeros > 0 && even_zeros == 0)
			return TextEncoding::Utf16Le;

		// In UTF-16 BE, ASCII/Latin characters have 0x00 in the high (even) byte.
		if (even_zeros > 0 && odd_zeros == 0)
			return TextEncoding::Utf16Be;

		return TextEncoding::ASCII;
	}
}

TextEncoding FileSytem::detect_encoding(const std::string& buffer)
{
	return detect_encoding(buffer.data(), buffer.size());
}

TextEncoding FileSytem::detect_encoding(const char* data, size_t size)
{
	if (data == nullptr || size == 0)
		return TextEncoding::ASCII;

	const auto* bytes = reinterpret_cast<const unsigned char*>(data);

	// 1. Check Byte Order Mark (BOM) signatures first.
	if (size >= 3 && bytes[0] == 0xEF && bytes[1] == 0xBB && bytes[2] == 0xBF)
		return TextEncoding::Utf8Bom;

	if (size >= 2 && bytes[0] == 0xFF && bytes[1] == 0xFE)
		return TextEncoding::Utf16Le;

	if (size >= 2 && bytes[0] == 0xFE && bytes[1] == 0xFF)
		return TextEncoding::Utf16Be;

	// 2. No BOM found: check for BOM-less UTF-16 via null-byte alignment.
	TextEncoding utf16_guess = detect_utf16_without_bom(bytes, size);
	if (utf16_guess != TextEncoding::ASCII)
		return utf16_guess;

	// 3. Validate whether the buffer is well-formed UTF-8 (including pure ASCII).
	if (is_valid_utf8(bytes, size))
		return TextEncoding::Utf8;

	return TextEncoding::ASCII;
}

__NVT_END