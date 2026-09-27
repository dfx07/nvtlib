#ifndef VNT_FILE_UTILS_H
#define VNT_FILE_UTILS_H


#include <core/export.h>

#include <vector>
#include <string>

__NVT_BEGIN

class VNTLIB_API FileSytem
{
public:
	static bool is_exits(const std::string& path);
	static bool create_folder(const std::string& utf8_path);
	static bool create_recursive_folder(const std::string& utf8_path);

	static std::vector<std::string> get_list_file(const std::string& utf8_path);

};

__NVT_END

#endif // VNT_FILE_UTILS_H