#include <core/vnt_socket.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
#endif

#include <algorithm>
#include <climits>

__NVT_BEGIN

namespace
{
#ifdef _WIN32
	static_assert(sizeof(uintptr_t) == sizeof(SOCKET), "uintptr_t must match SOCKET size.");

	// Process-wide Winsock2 initializer using thread-safe magic statics.
	struct WsaContext
	{
		int init_error;

		WsaContext()
			: init_error(0)
		{
			WSADATA wsa_data{};
			init_error = ::WSAStartup(MAKEWORD(2, 2), &wsa_data);
		}

		~WsaContext()
		{
			if (init_error == 0)
				::WSACleanup();
		}

		WsaContext(const WsaContext&) = delete;
		WsaContext& operator=(const WsaContext&) = delete;
	};

	bool ensure_winsock_initialized(int& out_error)
	{
		static WsaContext ctx;
		if (ctx.init_error != 0)
		{
			out_error = ctx.init_error;
			return false;
		}
		return true;
	}

	inline SOCKET to_native(uintptr_t handle)
	{
		return static_cast<SOCKET>(handle);
	}

	inline uintptr_t from_native(SOCKET sock)
	{
		return static_cast<uintptr_t>(sock);
	}
#endif
}

vnt_socket::vnt_socket()
	: m_handle(kInvalidHandle)
	, m_last_error(0)
{
}

vnt_socket::~vnt_socket()
{
	close();
}

vnt_socket::vnt_socket(vnt_socket&& other) noexcept
	: m_handle(other.m_handle)
	, m_last_error(other.m_last_error)
{
	other.m_handle = kInvalidHandle;
	other.m_last_error = 0;
}

vnt_socket& vnt_socket::operator=(vnt_socket&& other) noexcept
{
	if (this != &other)
	{
		close();
		m_handle = other.m_handle;
		m_last_error = other.m_last_error;
		other.m_handle = kInvalidHandle;
		other.m_last_error = 0;
	}
	return *this;
}

bool vnt_socket::connect(const std::string& host, uint16_t port)
{
#ifdef _WIN32
	if (!ensure_winsock_initialized(m_last_error))
		return false;

	close();

	addrinfo hints{};
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = SOCK_STREAM;
	hints.ai_protocol = IPPROTO_TCP;

	std::string port_str = std::to_string(port);
	addrinfo* result = nullptr;

	int gai_err = ::getaddrinfo(host.c_str(), port_str.c_str(), &hints, &result);
	if (gai_err != 0)
	{
		m_last_error = gai_err;
		return false;
	}

	SOCKET connected_sock = INVALID_SOCKET;
	for (addrinfo* ptr = result; ptr != nullptr; ptr = ptr->ai_next)
	{
		SOCKET sock = ::socket(ptr->ai_family, ptr->ai_socktype, ptr->ai_protocol);
		if (sock == INVALID_SOCKET)
		{
			m_last_error = ::WSAGetLastError();
			continue;
		}

		if (::connect(sock, ptr->ai_addr, static_cast<int>(ptr->ai_addrlen)) == SOCKET_ERROR)
		{
			m_last_error = ::WSAGetLastError();
			::closesocket(sock);
			continue;
		}

		connected_sock = sock;
		break;
	}

	::freeaddrinfo(result);

	if (connected_sock == INVALID_SOCKET)
		return false;

	m_handle = from_native(connected_sock);
	m_last_error = 0;
	return true;
#else
	(void)host;
	(void)port;
	return false;
#endif
}

bool vnt_socket::bind(uint16_t port, const std::string& bind_ip)
{
#ifdef _WIN32
	if (!ensure_winsock_initialized(m_last_error))
		return false;

	close();

	addrinfo hints{};
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_STREAM;
	hints.ai_protocol = IPPROTO_TCP;
	hints.ai_flags = AI_PASSIVE;

	std::string port_str = std::to_string(port);
	const char* node = bind_ip.empty() ? nullptr : bind_ip.c_str();
	addrinfo* result = nullptr;

	int gai_err = ::getaddrinfo(node, port_str.c_str(), &hints, &result);
	if (gai_err != 0)
	{
		m_last_error = gai_err;
		return false;
	}

	SOCKET sock = ::socket(result->ai_family, result->ai_socktype, result->ai_protocol);
	if (sock == INVALID_SOCKET)
	{
		m_last_error = ::WSAGetLastError();
		::freeaddrinfo(result);
		return false;
	}

	// Allow quick port reuse after server restart.
	BOOL reuse = TRUE;
	::setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));

	if (::bind(sock, result->ai_addr, static_cast<int>(result->ai_addrlen)) == SOCKET_ERROR)
	{
		m_last_error = ::WSAGetLastError();
		::closesocket(sock);
		::freeaddrinfo(result);
		return false;
	}

	::freeaddrinfo(result);

	m_handle = from_native(sock);
	m_last_error = 0;
	return true;
#else
	(void)port;
	(void)bind_ip;
	return false;
#endif
}

bool vnt_socket::listen(int backlog)
{
#ifdef _WIN32
	if (!is_valid())
	{
		m_last_error = WSAENOTSOCK;
		return false;
	}

	if (::listen(to_native(m_handle), backlog) == SOCKET_ERROR)
	{
		m_last_error = ::WSAGetLastError();
		return false;
	}

	m_last_error = 0;
	return true;
#else
	(void)backlog;
	return false;
#endif
}

bool vnt_socket::accept(vnt_socket& client_socket)
{
#ifdef _WIN32
	if (!is_valid())
	{
		m_last_error = WSAENOTSOCK;
		return false;
	}

	SOCKET accepted = ::accept(to_native(m_handle), nullptr, nullptr);
	if (accepted == INVALID_SOCKET)
	{
		m_last_error = ::WSAGetLastError();
		return false;
	}

	client_socket.close();
	client_socket.m_handle = from_native(accepted);
	client_socket.m_last_error = 0;
	m_last_error = 0;
	return true;
#else
	(void)client_socket;
	return false;
#endif
}

void vnt_socket::close()
{
#ifdef _WIN32
	if (is_valid())
	{
		::closesocket(to_native(m_handle));
		m_handle = kInvalidHandle;
	}
#endif
}

bool vnt_socket::is_valid() const
{
	return m_handle != kInvalidHandle;
}

int vnt_socket::send_bytes(const uint8_t* data, size_t size)
{
#ifdef _WIN32
	if (!is_valid())
	{
		m_last_error = WSAENOTSOCK;
		return -1;
	}

	if (size == 0)
		return 0;

	if (data == nullptr)
	{
		m_last_error = WSAEINVAL;
		return -1;
	}

	int chunk_size = static_cast<int>((std::min)(size, static_cast<size_t>(INT_MAX)));
	int sent = ::send(to_native(m_handle), reinterpret_cast<const char*>(data), chunk_size, 0);
	if (sent == SOCKET_ERROR)
	{
		m_last_error = ::WSAGetLastError();
		return -1;
	}

	m_last_error = 0;
	return sent;
#else
	(void)data;
	(void)size;
	return -1;
#endif
}

int vnt_socket::send_bytes(const std::vector<uint8_t>& data)
{
	return send_bytes(data.data(), data.size());
}

bool vnt_socket::send_all(const uint8_t* data, size_t size)
{
	if (size == 0)
		return is_valid();

	if (data == nullptr)
		return false;

	size_t total_sent = 0;
	while (total_sent < size)
	{
		int sent = send_bytes(data + total_sent, size - total_sent);
		if (sent <= 0)
			return false;

		total_sent += static_cast<size_t>(sent);
	}

	return true;
}

bool vnt_socket::send_all(const std::vector<uint8_t>& data)
{
	return send_all(data.data(), data.size());
}

int vnt_socket::receive_bytes(uint8_t* buffer, size_t max_size)
{
#ifdef _WIN32
	if (!is_valid())
	{
		m_last_error = WSAENOTSOCK;
		return -1;
	}

	if (max_size == 0)
		return 0;

	if (buffer == nullptr)
	{
		m_last_error = WSAEINVAL;
		return -1;
	}

	int chunk_size = static_cast<int>((std::min)(max_size, static_cast<size_t>(INT_MAX)));
	int received = ::recv(to_native(m_handle), reinterpret_cast<char*>(buffer), chunk_size, 0);
	if (received == SOCKET_ERROR)
	{
		m_last_error = ::WSAGetLastError();
		return -1;
	}

	m_last_error = 0;
	return received;
#else
	(void)buffer;
	(void)max_size;
	return -1;
#endif
}

int vnt_socket::receive_bytes(std::vector<uint8_t>& buffer, size_t max_size)
{
	if (max_size == 0)
	{
		buffer.clear();
		return 0;
	}

	buffer.resize(max_size);
	int received = receive_bytes(buffer.data(), max_size);
	if (received <= 0)
	{
		buffer.clear();
		return received;
	}

	buffer.resize(static_cast<size_t>(received));
	return received;
}

bool vnt_socket::receive_exact(uint8_t* buffer, size_t size)
{
	if (size == 0)
		return is_valid();

	if (buffer == nullptr)
		return false;

	size_t total_received = 0;
	while (total_received < size)
	{
		int received = receive_bytes(buffer + total_received, size - total_received);
		if (received <= 0)
			return false;

		total_received += static_cast<size_t>(received);
	}

	return true;
}

bool vnt_socket::receive_exact(std::vector<uint8_t>& buffer, size_t size)
{
	buffer.resize(size);
	if (!receive_exact(buffer.data(), size))
	{
		buffer.clear();
		return false;
	}
	return true;
}

bool vnt_socket::set_timeout(int recv_timeout_ms, int send_timeout_ms)
{
#ifdef _WIN32
	if (!is_valid())
	{
		m_last_error = WSAENOTSOCK;
		return false;
	}

	DWORD recv_tv = recv_timeout_ms > 0 ? static_cast<DWORD>(recv_timeout_ms) : 0;
	DWORD send_tv = send_timeout_ms > 0 ? static_cast<DWORD>(send_timeout_ms) : 0;

	if (::setsockopt(to_native(m_handle), SOL_SOCKET, SO_RCVTIMEO,
			reinterpret_cast<const char*>(&recv_tv), sizeof(recv_tv)) == SOCKET_ERROR)
	{
		m_last_error = ::WSAGetLastError();
		return false;
	}

	if (::setsockopt(to_native(m_handle), SOL_SOCKET, SO_SNDTIMEO,
			reinterpret_cast<const char*>(&send_tv), sizeof(send_tv)) == SOCKET_ERROR)
	{
		m_last_error = ::WSAGetLastError();
		return false;
	}

	m_last_error = 0;
	return true;
#else
	(void)recv_timeout_ms;
	(void)send_timeout_ms;
	return false;
#endif
}

bool vnt_socket::set_non_blocking(bool non_blocking)
{
#ifdef _WIN32
	if (!is_valid())
	{
		m_last_error = WSAENOTSOCK;
		return false;
	}

	u_long mode = non_blocking ? 1UL : 0UL;
	if (::ioctlsocket(to_native(m_handle), FIONBIO, &mode) == SOCKET_ERROR)
	{
		m_last_error = ::WSAGetLastError();
		return false;
	}

	m_last_error = 0;
	return true;
#else
	(void)non_blocking;
	return false;
#endif
}

int vnt_socket::get_last_error() const
{
	return m_last_error;
}

void vnt_socket::set_last_error(int error_code)
{
	m_last_error = error_code;
}

__NVT_END
