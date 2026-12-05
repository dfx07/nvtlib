#include <core/vnt_http_client.h>
#include <core/vnt_socket.h>
#include <core/vnt_sslsocket.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <memory>
#include <sstream>

__NVT_BEGIN

namespace
{
	struct ParsedUrl
	{
		std::string scheme;
		std::string host;
		uint16_t port = 0;
		std::string path;
		bool is_https = false;
	};

	std::string to_lower_ascii(std::string s)
	{
		for (char& ch : s)
			ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
		return s;
	}

	std::string trim_ascii(const std::string& s)
	{
		size_t start = 0;
		while (start < s.size() && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n'))
			++start;

		size_t end = s.size();
		while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n'))
			--end;

		return s.substr(start, end - start);
	}

	bool parse_url(const std::string& url, ParsedUrl& out, std::string& out_error)
	{
		size_t scheme_pos = url.find("://");
		if (scheme_pos == std::string::npos)
		{
			out_error = "Invalid URL: missing scheme (expected http:// or https://).";
			return false;
		}

		out.scheme = to_lower_ascii(url.substr(0, scheme_pos));
		if (out.scheme == "http")
		{
			out.is_https = false;
			out.port = 80;
		}
		else if (out.scheme == "https")
		{
			out.is_https = true;
			out.port = 443;
		}
		else
		{
			out_error = "Unsupported URL scheme: " + out.scheme;
			return false;
		}

		size_t authority_start = scheme_pos + 3;
		size_t path_pos = url.find_first_of("/?#", authority_start);
		std::string authority;
		if (path_pos == std::string::npos)
		{
			authority = url.substr(authority_start);
			out.path = "/";
		}
		else
		{
			authority = url.substr(authority_start, path_pos - authority_start);
			out.path = url.substr(path_pos);
			if (out.path[0] == '?')
				out.path = "/" + out.path;
		}

		if (authority.empty())
		{
			out_error = "Invalid URL: empty host.";
			return false;
		}

		// Strip optional userinfo if present.
		size_t at_pos = authority.rfind('@');
		if (at_pos != std::string::npos)
			authority = authority.substr(at_pos + 1);

		if (!authority.empty() && authority[0] == '[')
		{
			// Bracketed IPv6 host: [::1]:8080
			size_t close_bracket = authority.find(']');
			if (close_bracket == std::string::npos)
			{
				out_error = "Invalid URL: unclosed IPv6 bracket.";
				return false;
			}
			out.host = authority.substr(1, close_bracket - 1);
			if (close_bracket + 1 < authority.size() && authority[close_bracket + 1] == ':')
			{
				std::string port_str = authority.substr(close_bracket + 2);
				long p = std::strtol(port_str.c_str(), nullptr, 10);
				if (p <= 0 || p > 65535)
				{
					out_error = "Invalid URL port.";
					return false;
				}
				out.port = static_cast<uint16_t>(p);
			}
		}
		else
		{
			size_t colon_pos = authority.rfind(':');
			if (colon_pos != std::string::npos)
			{
				out.host = authority.substr(0, colon_pos);
				std::string port_str = authority.substr(colon_pos + 1);
				long p = std::strtol(port_str.c_str(), nullptr, 10);
				if (p <= 0 || p > 65535)
				{
					out_error = "Invalid URL port.";
					return false;
				}
				out.port = static_cast<uint16_t>(p);
			}
			else
			{
				out.host = authority;
			}
		}

		if (out.host.empty())
		{
			out_error = "Invalid URL: empty host.";
			return false;
		}

		return true;
	}

	bool has_header_ci(const std::map<std::string, std::string>& headers, const std::string& target)
	{
		std::string lower_target = to_lower_ascii(target);
		for (const auto& kv : headers)
		{
			if (to_lower_ascii(kv.first) == lower_target)
				return true;
		}
		return false;
	}

	std::string build_raw_request(const vnt_http_request& req, const ParsedUrl& url)
	{
		std::ostringstream oss;
		std::string method = req.method.empty() ? "GET" : req.method;
		oss << method << " " << url.path << " HTTP/1.1\r\n";

		if (!has_header_ci(req.headers, "Host"))
		{
			bool default_port = (!url.is_https && url.port == 80) || (url.is_https && url.port == 443);
			oss << "Host: " << url.host;
			if (!default_port)
				oss << ":" << url.port;
			oss << "\r\n";
		}

		if (!has_header_ci(req.headers, "User-Agent"))
			oss << "User-Agent: vntlib/1.0\r\n";

		if (!has_header_ci(req.headers, "Connection"))
			oss << "Connection: close\r\n";

		if (!req.body.empty() && !has_header_ci(req.headers, "Content-Length"))
			oss << "Content-Length: " << req.body.size() << "\r\n";

		for (const auto& kv : req.headers)
			oss << kv.first << ": " << kv.second << "\r\n";

		oss << "\r\n";
		return oss.str();
	}

	bool read_until_headers_end(
		vnt_socket& sock,
		std::vector<uint8_t>& buffer,
		size_t& header_end_pos,
		std::string& out_error)
	{
		static const char kHeaderSep[] = "\r\n\r\n";
		constexpr size_t kReadChunk = 4096;

		while (true)
		{
			if (buffer.size() >= 4)
			{
				auto it = std::search(buffer.begin(), buffer.end(), kHeaderSep, kHeaderSep + 4);
				if (it != buffer.end())
				{
					header_end_pos = static_cast<size_t>(std::distance(buffer.begin(), it));
					return true;
				}
			}

			uint8_t tmp[kReadChunk];
			int n = sock.receive_bytes(tmp, sizeof(tmp));
			if (n < 0)
			{
				out_error = "Socket receive failed while reading HTTP headers (error " +
					std::to_string(sock.get_last_error()) + ").";
				return false;
			}
			if (n == 0)
			{
				out_error = "Connection closed before HTTP headers were complete.";
				return false;
			}

			buffer.insert(buffer.end(), tmp, tmp + n);
		}
	}

	bool parse_response_headers(
		const std::string& raw_headers,
		vnt_http_response& response,
		std::string& out_error)
	{
		size_t line_end = raw_headers.find("\r\n");
		std::string status_line = (line_end == std::string::npos)
			? raw_headers
			: raw_headers.substr(0, line_end);

		// Expected format: HTTP/1.1 200 OK
		size_t first_space = status_line.find(' ');
		if (first_space == std::string::npos)
		{
			out_error = "Malformed HTTP status line: " + status_line;
			return false;
		}

		size_t second_space = status_line.find(' ', first_space + 1);
		std::string code_str = (second_space == std::string::npos)
			? status_line.substr(first_space + 1)
			: status_line.substr(first_space + 1, second_space - first_space - 1);

		response.status_code = static_cast<int>(std::strtol(code_str.c_str(), nullptr, 10));
		response.status_text = (second_space == std::string::npos)
			? ""
			: trim_ascii(status_line.substr(second_space + 1));

		if (response.status_code <= 0)
		{
			out_error = "Invalid HTTP status code in status line: " + status_line;
			return false;
		}

		response.headers.clear();
		if (line_end == std::string::npos)
			return true;

		size_t pos = line_end + 2;
		while (pos < raw_headers.size())
		{
			size_t next_end = raw_headers.find("\r\n", pos);
			std::string line = (next_end == std::string::npos)
				? raw_headers.substr(pos)
				: raw_headers.substr(pos, next_end - pos);

			size_t colon = line.find(':');
			if (colon != std::string::npos)
			{
				std::string key = trim_ascii(line.substr(0, colon));
				std::string val = trim_ascii(line.substr(colon + 1));
				response.headers[key] = val;
			}

			if (next_end == std::string::npos)
				break;
			pos = next_end + 2;
		}

		return true;
	}

	bool read_chunked_body(
		vnt_socket& sock,
		std::vector<uint8_t>& raw_buf,
		std::vector<uint8_t>& out_body,
		std::string& out_error)
	{
		out_body.clear();
		constexpr size_t kReadChunk = 8192;

		auto ensure_bytes = [&](size_t needed) -> bool
		{
			while (raw_buf.size() < needed)
			{
				uint8_t tmp[kReadChunk];
				int n = sock.receive_bytes(tmp, sizeof(tmp));
				if (n < 0)
				{
					out_error = "Socket receive failed during chunked body.";
					return false;
				}
				if (n == 0)
				{
					out_error = "Unexpected EOF during chunked body.";
					return false;
				}
				raw_buf.insert(raw_buf.end(), tmp, tmp + n);
			}
			return true;
		};

		while (true)
		{
			// Find CRLF terminating the chunk-size line.
			size_t crlf_pos = std::string::npos;
			while (true)
			{
				static const char kCrlf[] = "\r\n";
				if (raw_buf.size() >= 2)
				{
					auto it = std::search(raw_buf.begin(), raw_buf.end(), kCrlf, kCrlf + 2);
					if (it != raw_buf.end())
					{
						crlf_pos = static_cast<size_t>(std::distance(raw_buf.begin(), it));
						break;
					}
				}

				uint8_t tmp[kReadChunk];
				int n = sock.receive_bytes(tmp, sizeof(tmp));
				if (n < 0)
				{
					out_error = "Socket receive failed while reading chunk size.";
					return false;
				}
				if (n == 0)
				{
					out_error = "Unexpected EOF while reading chunk size.";
					return false;
				}
				raw_buf.insert(raw_buf.end(), tmp, tmp + n);
			}

			std::string size_line(
				reinterpret_cast<const char*>(raw_buf.data()),
				crlf_pos);
			size_t semi = size_line.find(';');
			if (semi != std::string::npos)
				size_line = size_line.substr(0, semi);

			unsigned long chunk_size = std::strtoul(trim_ascii(size_line).c_str(), nullptr, 16);
			raw_buf.erase(raw_buf.begin(), raw_buf.begin() + static_cast<ptrdiff_t>(crlf_pos + 2));

			if (chunk_size == 0)
				return true;

			if (!ensure_bytes(chunk_size + 2))
				return false;

			out_body.insert(
				out_body.end(),
				raw_buf.begin(),
				raw_buf.begin() + static_cast<ptrdiff_t>(chunk_size));

			raw_buf.erase(raw_buf.begin(), raw_buf.begin() + static_cast<ptrdiff_t>(chunk_size + 2));
		}
	}

	std::string resolve_redirect_url(const ParsedUrl& base, const std::string& location)
	{
		if (location.find("http://") == 0 || location.find("https://") == 0)
			return location;

		std::ostringstream origin;
		origin << base.scheme << "://" << base.host;
		bool default_port = (!base.is_https && base.port == 80) || (base.is_https && base.port == 443);
		if (!default_port)
			origin << ":" << base.port;

		if (!location.empty() && location[0] == '/')
			return origin.str() + location;

		return origin.str() + "/" + location;
	}
}

bool vnt_http_response::ok() const
{
	return status_code >= 200 && status_code < 300;
}

std::string vnt_http_response::body_as_string() const
{
	if (body.empty())
		return std::string();
	return std::string(reinterpret_cast<const char*>(body.data()), body.size());
}

std::string vnt_http_response::get_header(const std::string& name) const
{
	std::string lower_name = to_lower_ascii(name);
	for (const auto& kv : headers)
	{
		if (to_lower_ascii(kv.first) == lower_name)
			return kv.second;
	}
	return std::string();
}

vnt_http_client::vnt_http_client()
	: m_timeout_ms(30000)
	, m_verify_ssl(true)
	, m_follow_redirects(true)
	, m_max_redirects(5)
{
}

vnt_http_client::~vnt_http_client() = default;

void vnt_http_client::set_timeout(int timeout_ms)
{
	m_timeout_ms = timeout_ms;
}

void vnt_http_client::set_verify_ssl(bool verify)
{
	m_verify_ssl = verify;
}

void vnt_http_client::set_follow_redirects(bool follow, int max_redirects)
{
	m_follow_redirects = follow;
	m_max_redirects = max_redirects;
}

bool vnt_http_client::send(const vnt_http_request& request, vnt_http_response& response)
{
	vnt_http_request current_req = request;
	m_last_error.clear();

	for (int redirect_count = 0; redirect_count <= m_max_redirects; ++redirect_count)
	{
		response = vnt_http_response{};

		ParsedUrl url;
		if (!parse_url(current_req.url, url, m_last_error))
			return false;

		std::unique_ptr<vnt_socket> sock;
		if (url.is_https)
		{
			auto ssl = std::make_unique<vnt_sslsocket>();
			ssl->set_verify_certificate(m_verify_ssl);
			sock = std::move(ssl);
		}
		else
		{
			sock = std::make_unique<vnt_socket>();
		}

		if (!sock->connect(url.host, url.port))
		{
			m_last_error = "Failed to connect to " + url.host + ":" + std::to_string(url.port) +
				" (error " + std::to_string(sock->get_last_error()) + ").";
			return false;
		}

		if (m_timeout_ms > 0)
			sock->set_timeout(m_timeout_ms, m_timeout_ms);

		std::string raw_header = build_raw_request(current_req, url);
		if (!sock->send_all(reinterpret_cast<const uint8_t*>(raw_header.data()), raw_header.size()))
		{
			m_last_error = "Failed to send HTTP request headers (error " +
				std::to_string(sock->get_last_error()) + ").";
			return false;
		}

		if (!current_req.body.empty())
		{
			if (!sock->send_all(current_req.body))
			{
				m_last_error = "Failed to send HTTP request body (error " +
					std::to_string(sock->get_last_error()) + ").";
				return false;
			}
		}

		std::vector<uint8_t> recv_buf;
		size_t header_end_pos = 0;
		if (!read_until_headers_end(*sock, recv_buf, header_end_pos, m_last_error))
			return false;

		std::string raw_resp_headers(
			reinterpret_cast<const char*>(recv_buf.data()),
			header_end_pos);

		if (!parse_response_headers(raw_resp_headers, response, m_last_error))
			return false;

		// Remove parsed headers and "\r\n\r\n" separator, leaving initial body bytes.
		recv_buf.erase(recv_buf.begin(), recv_buf.begin() + static_cast<ptrdiff_t>(header_end_pos + 4));

		std::string method_upper = current_req.method;
		for (char& ch : method_upper)
			ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));

		if (method_upper != "HEAD" &&
			response.status_code != 204 &&
			response.status_code != 304)
		{
			std::string te = to_lower_ascii(response.get_header("Transfer-Encoding"));
			std::string cl = response.get_header("Content-Length");

			if (te.find("chunked") != std::string::npos)
			{
				if (!read_chunked_body(*sock, recv_buf, response.body, m_last_error))
					return false;
			}
			else if (!cl.empty())
			{
				size_t content_length = static_cast<size_t>(std::strtoull(cl.c_str(), nullptr, 10));
				response.body = std::move(recv_buf);
				while (response.body.size() < content_length)
				{
					uint8_t tmp[8192];
					size_t remaining = content_length - response.body.size();
					int n = sock->receive_bytes(tmp, (std::min)(sizeof(tmp), remaining));
					if (n <= 0)
					{
						m_last_error = "Unexpected EOF before Content-Length bytes were received.";
						return false;
					}
					response.body.insert(response.body.end(), tmp, tmp + n);
				}
			}
			else
			{
				// No Content-Length or chunked encoding: read until peer closes connection.
				response.body = std::move(recv_buf);
				uint8_t tmp[8192];
				while (true)
				{
					int n = sock->receive_bytes(tmp, sizeof(tmp));
					if (n < 0)
					{
						m_last_error = "Socket receive failed while reading response body.";
						return false;
					}
					if (n == 0)
						break;
					response.body.insert(response.body.end(), tmp, tmp + n);
				}
			}
		}

		sock->close();

		// Handle HTTP redirects if enabled.
		bool is_redirect = (response.status_code == 301 ||
			response.status_code == 302 ||
			response.status_code == 303 ||
			response.status_code == 307 ||
			response.status_code == 308);

		if (m_follow_redirects && is_redirect)
		{
			std::string location = response.get_header("Location");
			if (!location.empty() && redirect_count < m_max_redirects)
			{
				current_req.url = resolve_redirect_url(url, location);
				if (response.status_code == 303 ||
					((response.status_code == 301 || response.status_code == 302) && method_upper == "POST"))
				{
					current_req.method = "GET";
					current_req.body.clear();
				}
				continue;
			}
		}

		return true;
	}

	m_last_error = "Exceeded maximum redirect limit.";
	return false;
}

bool vnt_http_client::get(
	const std::string& url,
	vnt_http_response& response,
	const std::map<std::string, std::string>& headers)
{
	vnt_http_request req;
	req.method = "GET";
	req.url = url;
	req.headers = headers;
	return send(req, response);
}

bool vnt_http_client::post(
	const std::string& url,
	const std::vector<uint8_t>& body,
	vnt_http_response& response,
	const std::string& content_type,
	const std::map<std::string, std::string>& headers)
{
	vnt_http_request req;
	req.method = "POST";
	req.url = url;
	req.headers = headers;
	if (!content_type.empty() && !has_header_ci(req.headers, "Content-Type"))
		req.headers["Content-Type"] = content_type;
	req.body = body;
	return send(req, response);
}

bool vnt_http_client::post(
	const std::string& url,
	const std::string& body,
	vnt_http_response& response,
	const std::string& content_type,
	const std::map<std::string, std::string>& headers)
{
	std::vector<uint8_t> bytes(body.begin(), body.end());
	return post(url, bytes, response, content_type, headers);
}

std::string vnt_http_client::get_last_error() const
{
	return m_last_error;
}

__NVT_END
