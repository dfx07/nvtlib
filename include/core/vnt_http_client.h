#ifndef VNT_HTTP_CLIENT_H
#define VNT_HTTP_CLIENT_H

#include <core/export.h>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

__NVT_BEGIN

struct VNTLIB_API HttpRequest
{
	std::string method = "GET";
	std::string url;
	std::map<std::string, std::string> headers;
	std::vector<uint8_t> body;
};

struct VNTLIB_API HttpResponse
{
	int status_code = 0;
	std::string status_text;
	std::map<std::string, std::string> headers;
	std::vector<uint8_t> body;

	// Return true when status_code is in the 2xx success range.
	bool ok() const;

	// Return the response body decoded as a UTF-8/raw std::string.
	std::string body_as_string() const;

	// Case-insensitive header lookup; returns empty string if not present.
	std::string get_header(const std::string& name) const;
};

// Lightweight HTTP/1.1 client supporting both HTTP (vnt_socket) and HTTPS (vnt_sslsocket).
class VNTLIB_API vnt_http_client
{
public:
	vnt_http_client();
	~vnt_http_client();

	// Configure socket send/receive timeout in milliseconds (default: 30000 ms).
	void set_timeout(int timeout_ms);

	// Enable or disable TLS certificate verification for HTTPS requests (default: true).
	void set_verify_ssl(bool verify);

	// Configure automatic HTTP redirect following (301, 302, 303, 307, 308).
	void set_follow_redirects(bool follow, int max_redirects = 5);

	// Execute an HTTP/HTTPS request and populate `response`.
	bool send(const HttpRequest& request, HttpResponse& response);

	// Convenience helpers for common HTTP methods.
	bool get(
		const std::string& url,
		HttpResponse& response,
		const std::map<std::string, std::string>& headers = {});

	bool post(
		const std::string& url,
		const std::vector<uint8_t>& body,
		HttpResponse& response,
		const std::string& content_type = "application/octet-stream",
		const std::map<std::string, std::string>& headers = {});

	bool post(
		const std::string& url,
		const std::string& body,
		HttpResponse& response,
		const std::string& content_type = "application/json",
		const std::map<std::string, std::string>& headers = {});

	// Return a human-readable description of the last failure.
	std::string get_last_error() const;

private:
	int m_timeout_ms;
	bool m_verify_ssl;
	bool m_follow_redirects;
	int m_max_redirects;
	std::string m_last_error;
};

__NVT_END

#endif // VNT_HTTP_CLIENT_H
