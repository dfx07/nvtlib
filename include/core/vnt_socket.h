#ifndef VNT_SOCKET_H
#define VNT_SOCKET_H

#include <core/export.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

__NVT_BEGIN

// TCP/IP socket wrapper built on Windows Sockets (Winsock2) for byte-level I/O.
class VNTLIB_API vnt_socket
{
public:
	vnt_socket();
	virtual ~vnt_socket();

	// Non-copyable to prevent double-closing the underlying socket handle.
	vnt_socket(const vnt_socket&) = delete;
	vnt_socket& operator=(const vnt_socket&) = delete;

	// Movable to transfer ownership of the underlying socket handle.
	vnt_socket(vnt_socket&& other) noexcept;
	vnt_socket& operator=(vnt_socket&& other) noexcept;

	// Connect to a remote host (IPv4, IPv6, or hostname) on the specified port.
	virtual bool connect(const std::string& host, uint16_t port);

	// Bind to a local address/port and start listening for incoming connections.
	bool bind(uint16_t port, const std::string& bind_ip = "");
	bool listen(int backlog = 128);
	bool accept(vnt_socket& client_socket);

	// Close the socket if it is currently open.
	virtual void close();

	// Return true if the underlying socket handle is valid.
	bool is_valid() const;

	// Send up to `size` raw bytes. Returns bytes sent, or -1 on error.
	virtual int send_bytes(const uint8_t* data, size_t size);
	int send_bytes(const std::vector<uint8_t>& data);

	// Send all bytes in the buffer, looping until complete or an error occurs.
	bool send_all(const uint8_t* data, size_t size);
	bool send_all(const std::vector<uint8_t>& data);

	// Receive up to `max_size` raw bytes.
	// Returns > 0 on success, 0 if the peer closed the connection, or -1 on error.
	virtual int receive_bytes(uint8_t* buffer, size_t max_size);
	int receive_bytes(std::vector<uint8_t>& buffer, size_t max_size);

	// Receive exactly `size` bytes, looping until complete or connection/error failure.
	bool receive_exact(uint8_t* buffer, size_t size);
	bool receive_exact(std::vector<uint8_t>& buffer, size_t size);

	// Configure socket receive/send timeouts in milliseconds (0 = infinite).
	bool set_timeout(int recv_timeout_ms, int send_timeout_ms);

	// Toggle non-blocking mode on the socket.
	bool set_non_blocking(bool non_blocking);

	// Return the last Winsock error code captured by this instance.
	int get_last_error() const;

protected:
	void set_last_error(int error_code);

private:
	static constexpr uintptr_t kInvalidHandle = ~static_cast<uintptr_t>(0);

	uintptr_t m_handle;
	int m_last_error;
};

__NVT_END

#endif // VNT_SOCKET_H
