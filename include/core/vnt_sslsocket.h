#ifndef VNT_SSLSOCKET_H
#define VNT_SSLSOCKET_H

#include <core/vnt_socket.h>

#include <memory>
#include <string>

__NVT_BEGIN

// TLS/SSL socket wrapper built on Windows Schannel (SSPI) over vnt_socket.
class VNTLIB_API vnt_sslsocket : public vnt_socket
{
public:
	vnt_sslsocket();
	~vnt_sslsocket() override;

	vnt_sslsocket(const vnt_sslsocket&) = delete;
	vnt_sslsocket& operator=(const vnt_sslsocket&) = delete;

	vnt_sslsocket(vnt_sslsocket&& other) noexcept;
	vnt_sslsocket& operator=(vnt_sslsocket&& other) noexcept;

	// Enable or disable server certificate validation (enabled by default).
	void set_verify_certificate(bool verify);
	bool get_verify_certificate() const;

	// Connect over TCP and perform the Schannel TLS handshake with SNI.
	bool connect(const std::string& host, uint16_t port) override;

	// Send TLS shutdown alert, release Schannel state, and close the socket.
	void close() override;

	// Encrypt and send up to `size` plaintext bytes. Returns plaintext bytes sent, or -1 on error.
	int send_bytes(const uint8_t* data, size_t size) override;

	// Receive and decrypt up to `max_size` plaintext bytes.
	// Returns > 0 on success, 0 on graceful TLS/TCP close, or -1 on error.
	int receive_bytes(uint8_t* buffer, size_t max_size) override;

private:
	struct Impl;
	std::unique_ptr<Impl> m_impl;
};

__NVT_END

#endif // VNT_SSLSOCKET_H
