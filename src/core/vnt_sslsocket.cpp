#include <core/vnt_sslsocket.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef SECURITY_WIN32
#define SECURITY_WIN32
#endif
#include <windows.h>
#include <winsock2.h>
#include <security.h>
#include <schannel.h>
#pragma comment(lib, "secur32.lib")
#endif

#include <algorithm>
#include <cstring>
#include <vector>

__NVT_BEGIN

struct vnt_sslsocket::Impl
{
	bool verify_certificate = true;

#ifdef _WIN32
	CredHandle cred_handle{};
	CtxtHandle ctxt_handle{};
	bool has_cred = false;
	bool has_ctxt = false;
	bool handshake_done = false;
	bool peer_closed = false;

	SecPkgContext_StreamSizes stream_sizes{};
	std::vector<uint8_t> encrypted_recv_buf;
	std::vector<uint8_t> decrypted_buf;

	void reset_security_state()
	{
		if (has_ctxt)
		{
			::DeleteSecurityContext(&ctxt_handle);
			has_ctxt = false;
		}
		if (has_cred)
		{
			::FreeCredentialsHandle(&cred_handle);
			has_cred = false;
		}
		handshake_done = false;
		peer_closed = false;
		std::memset(&stream_sizes, 0, sizeof(stream_sizes));
		encrypted_recv_buf.clear();
		decrypted_buf.clear();
	}
#endif
};

vnt_sslsocket::vnt_sslsocket()
	: m_impl(std::make_unique<Impl>())
{
}

vnt_sslsocket::~vnt_sslsocket()
{
	close();
}

vnt_sslsocket::vnt_sslsocket(vnt_sslsocket&& other) noexcept
	: vnt_socket(std::move(other))
	, m_impl(std::move(other.m_impl))
{
	if (!other.m_impl)
		other.m_impl = std::make_unique<Impl>();
}

vnt_sslsocket& vnt_sslsocket::operator=(vnt_sslsocket&& other) noexcept
{
	if (this != &other)
	{
		close();
		vnt_socket::operator=(std::move(other));
		m_impl = std::move(other.m_impl);
		if (!other.m_impl)
			other.m_impl = std::make_unique<Impl>();
	}
	return *this;
}

void vnt_sslsocket::set_verify_certificate(bool verify)
{
	m_impl->verify_certificate = verify;
}

bool vnt_sslsocket::get_verify_certificate() const
{
	return m_impl->verify_certificate;
}

bool vnt_sslsocket::connect(const std::string& host, uint16_t port)
{
#ifdef _WIN32
	close();

	// 1. Establish the underlying TCP connection.
	if (!vnt_socket::connect(host, port))
		return false;

	// 2. Acquire outbound Schannel client credentials.
	SCHANNEL_CRED schannel_cred{};
	schannel_cred.dwVersion = SCHANNEL_CRED_VERSION;
	schannel_cred.dwFlags = SCH_CRED_NO_DEFAULT_CREDS | SCH_USE_STRONG_CRYPTO;
	if (m_impl->verify_certificate)
	{
		schannel_cred.dwFlags |= SCH_CRED_AUTO_CRED_VALIDATION;
	}
	else
	{
		schannel_cred.dwFlags |= SCH_CRED_MANUAL_CRED_VALIDATION |
			SCH_CRED_IGNORE_NO_REVOCATION_CHECK |
			SCH_CRED_IGNORE_REVOCATION_OFFLINE;
	}

	TimeStamp ts_expiry{};
	SECURITY_STATUS status = ::AcquireCredentialsHandleA(
		nullptr,
		const_cast<LPSTR>(UNISP_NAME_A),
		SECPKG_CRED_OUTBOUND,
		nullptr,
		&schannel_cred,
		nullptr,
		nullptr,
		&m_impl->cred_handle,
		&ts_expiry);

	if (status != SEC_E_OK)
	{
		set_last_error(static_cast<int>(status));
		close();
		return false;
	}
	m_impl->has_cred = true;

	// 3. Perform the TLS handshake loop with SNI target name.
	DWORD sspi_flags = ISC_REQ_SEQUENCE_DETECT |
		ISC_REQ_REPLAY_DETECT |
		ISC_REQ_CONFIDENTIALITY |
		ISC_REQ_EXTENDED_ERROR |
		ISC_REQ_ALLOCATE_MEMORY |
		ISC_REQ_STREAM;

	if (!m_impl->verify_certificate)
		sspi_flags |= ISC_REQ_MANUAL_CRED_VALIDATION;

	DWORD out_flags = 0;
	SecBuffer out_bufs[1]{};
	out_bufs[0].BufferType = SECBUFFER_TOKEN;
	SecBufferDesc out_desc{ SECBUFFER_VERSION, 1, out_bufs };

	status = ::InitializeSecurityContextA(
		&m_impl->cred_handle,
		nullptr,
		const_cast<SEC_CHAR*>(host.c_str()),
		sspi_flags,
		0,
		SECURITY_NATIVE_DREP,
		nullptr,
		0,
		&m_impl->ctxt_handle,
		&out_desc,
		&out_flags,
		&ts_expiry);

	if (status != SEC_I_CONTINUE_NEEDED && status != SEC_E_OK)
	{
		if (out_bufs[0].pvBuffer != nullptr)
			::FreeContextBuffer(out_bufs[0].pvBuffer);
		set_last_error(static_cast<int>(status));
		close();
		return false;
	}
	m_impl->has_ctxt = true;

	if (out_bufs[0].cbBuffer > 0 && out_bufs[0].pvBuffer != nullptr)
	{
		bool sent_ok = vnt_socket::send_all(
			static_cast<const uint8_t*>(out_bufs[0].pvBuffer),
			static_cast<size_t>(out_bufs[0].cbBuffer));
		::FreeContextBuffer(out_bufs[0].pvBuffer);
		if (!sent_ok)
		{
			close();
			return false;
		}
	}

	std::vector<uint8_t>& recv_buf = m_impl->encrypted_recv_buf;
	constexpr size_t kHandshakeReadChunk = 16384;

	while (status == SEC_I_CONTINUE_NEEDED ||
		status == SEC_E_INCOMPLETE_MESSAGE ||
		status == SEC_I_INCOMPLETE_CREDENTIALS)
	{
		if (recv_buf.empty() || status == SEC_E_INCOMPLETE_MESSAGE)
		{
			uint8_t tmp[kHandshakeReadChunk];
			int n = vnt_socket::receive_bytes(tmp, sizeof(tmp));
			if (n <= 0)
			{
				if (n == 0)
					set_last_error(static_cast<int>(SEC_E_INCOMPLETE_MESSAGE));
				close();
				return false;
			}
			recv_buf.insert(recv_buf.end(), tmp, tmp + n);
		}

		SecBuffer in_bufs[2]{};
		in_bufs[0].pvBuffer = recv_buf.data();
		in_bufs[0].cbBuffer = static_cast<unsigned long>(recv_buf.size());
		in_bufs[0].BufferType = SECBUFFER_TOKEN;
		in_bufs[1].BufferType = SECBUFFER_EMPTY;
		SecBufferDesc in_desc{ SECBUFFER_VERSION, 2, in_bufs };

		out_bufs[0] = { 0, SECBUFFER_TOKEN, nullptr };

		status = ::InitializeSecurityContextA(
			&m_impl->cred_handle,
			&m_impl->ctxt_handle,
			const_cast<SEC_CHAR*>(host.c_str()),
			sspi_flags,
			0,
			SECURITY_NATIVE_DREP,
			&in_desc,
			0,
			nullptr,
			&out_desc,
			&out_flags,
			&ts_expiry);

		if (status == SEC_E_OK || status == SEC_I_CONTINUE_NEEDED)
		{
			if (out_bufs[0].cbBuffer > 0 && out_bufs[0].pvBuffer != nullptr)
			{
				bool sent_ok = vnt_socket::send_all(
					static_cast<const uint8_t*>(out_bufs[0].pvBuffer),
					static_cast<size_t>(out_bufs[0].cbBuffer));
				::FreeContextBuffer(out_bufs[0].pvBuffer);
				if (!sent_ok)
				{
					close();
					return false;
				}
			}

			// Preserve any trailing encrypted application bytes for receive_bytes().
			if (in_bufs[1].BufferType == SECBUFFER_EXTRA && in_bufs[1].cbBuffer > 0)
			{
				size_t extra_size = static_cast<size_t>(in_bufs[1].cbBuffer);
				size_t consumed = recv_buf.size() - extra_size;
				recv_buf.erase(recv_buf.begin(), recv_buf.begin() + static_cast<ptrdiff_t>(consumed));
			}
			else
			{
				recv_buf.clear();
			}
		}
		else if (status == SEC_E_INCOMPLETE_MESSAGE)
		{
			if (out_bufs[0].pvBuffer != nullptr)
				::FreeContextBuffer(out_bufs[0].pvBuffer);
		}
		else
		{
			if (out_bufs[0].pvBuffer != nullptr)
				::FreeContextBuffer(out_bufs[0].pvBuffer);
			set_last_error(static_cast<int>(status));
			close();
			return false;
		}
	}

	// 4. Query TLS stream header/trailer/max-message sizes for EncryptMessage().
	status = ::QueryContextAttributesA(&m_impl->ctxt_handle, SECPKG_ATTR_STREAM_SIZES, &m_impl->stream_sizes);
	if (status != SEC_E_OK)
	{
		set_last_error(static_cast<int>(status));
		close();
		return false;
	}

	m_impl->handshake_done = true;
	set_last_error(0);
	return true;
#else
	(void)host;
	(void)port;
	return false;
#endif
}

void vnt_sslsocket::close()
{
#ifdef _WIN32
	if (m_impl && m_impl->handshake_done && is_valid())
	{
		// Best-effort TLS close_notify alert before closing TCP socket.
		DWORD shutdown_type = SCHANNEL_SHUTDOWN;
		SecBuffer ctrl_buf{ sizeof(shutdown_type), SECBUFFER_TOKEN, &shutdown_type };
		SecBufferDesc ctrl_desc{ SECBUFFER_VERSION, 1, &ctrl_buf };

		if (::ApplyControlToken(&m_impl->ctxt_handle, &ctrl_desc) == SEC_E_OK)
		{
			DWORD sspi_flags = ISC_REQ_SEQUENCE_DETECT |
				ISC_REQ_REPLAY_DETECT |
				ISC_REQ_CONFIDENTIALITY |
				ISC_REQ_EXTENDED_ERROR |
				ISC_REQ_ALLOCATE_MEMORY |
				ISC_REQ_STREAM;

			DWORD out_flags = 0;
			TimeStamp ts_expiry{};
			SecBuffer out_buf{ 0, SECBUFFER_TOKEN, nullptr };
			SecBufferDesc out_desc{ SECBUFFER_VERSION, 1, &out_buf };

			SECURITY_STATUS st = ::InitializeSecurityContextA(
				&m_impl->cred_handle,
				&m_impl->ctxt_handle,
				nullptr,
				sspi_flags,
				0,
				SECURITY_NATIVE_DREP,
				nullptr,
				0,
				nullptr,
				&out_desc,
				&out_flags,
				&ts_expiry);

			if ((st == SEC_E_OK || st == SEC_I_CONTEXT_EXPIRED) &&
				out_buf.cbBuffer > 0 && out_buf.pvBuffer != nullptr)
			{
				vnt_socket::send_all(
					static_cast<const uint8_t*>(out_buf.pvBuffer),
					static_cast<size_t>(out_buf.cbBuffer));
				::FreeContextBuffer(out_buf.pvBuffer);
			}
		}
	}

	if (m_impl)
		m_impl->reset_security_state();
#endif
	vnt_socket::close();
}

int vnt_sslsocket::send_bytes(const uint8_t* data, size_t size)
{
#ifdef _WIN32
	if (!is_valid() || !m_impl->handshake_done)
	{
		set_last_error(WSAENOTCONN);
		return -1;
	}

	if (size == 0)
		return 0;

	if (data == nullptr)
	{
		set_last_error(WSAEINVAL);
		return -1;
	}

	const size_t max_msg = m_impl->stream_sizes.cbMaximumMessage;
	const size_t chunk_len = (std::min)(size, max_msg);

	const size_t header_size = m_impl->stream_sizes.cbHeader;
	const size_t trailer_size = m_impl->stream_sizes.cbTrailer;

	std::vector<uint8_t> record(header_size + chunk_len + trailer_size);
	std::memcpy(record.data() + header_size, data, chunk_len);

	SecBuffer bufs[4]{};
	bufs[0].pvBuffer = record.data();
	bufs[0].cbBuffer = static_cast<unsigned long>(header_size);
	bufs[0].BufferType = SECBUFFER_STREAM_HEADER;

	bufs[1].pvBuffer = record.data() + header_size;
	bufs[1].cbBuffer = static_cast<unsigned long>(chunk_len);
	bufs[1].BufferType = SECBUFFER_DATA;

	bufs[2].pvBuffer = record.data() + header_size + chunk_len;
	bufs[2].cbBuffer = static_cast<unsigned long>(trailer_size);
	bufs[2].BufferType = SECBUFFER_STREAM_TRAILER;

	bufs[3].BufferType = SECBUFFER_EMPTY;

	SecBufferDesc desc{ SECBUFFER_VERSION, 4, bufs };
	SECURITY_STATUS status = ::EncryptMessage(&m_impl->ctxt_handle, 0, &desc, 0);
	if (status != SEC_E_OK)
	{
		set_last_error(static_cast<int>(status));
		return -1;
	}

	size_t total_wire_bytes = static_cast<size_t>(bufs[0].cbBuffer) +
		static_cast<size_t>(bufs[1].cbBuffer) +
		static_cast<size_t>(bufs[2].cbBuffer);

	if (!vnt_socket::send_all(record.data(), total_wire_bytes))
		return -1;

	set_last_error(0);
	return static_cast<int>(chunk_len);
#else
	(void)data;
	(void)size;
	return -1;
#endif
}

int vnt_sslsocket::receive_bytes(uint8_t* buffer, size_t max_size)
{
#ifdef _WIN32
	if (!is_valid() || !m_impl->handshake_done)
	{
		set_last_error(WSAENOTCONN);
		return -1;
	}

	if (max_size == 0)
		return 0;

	if (buffer == nullptr)
	{
		set_last_error(WSAEINVAL);
		return -1;
	}

	// Serve buffered plaintext from a previous TLS record before reading from socket.
	if (!m_impl->decrypted_buf.empty())
	{
		size_t copy_len = (std::min)(max_size, m_impl->decrypted_buf.size());
		std::memcpy(buffer, m_impl->decrypted_buf.data(), copy_len);
		m_impl->decrypted_buf.erase(
			m_impl->decrypted_buf.begin(),
			m_impl->decrypted_buf.begin() + static_cast<ptrdiff_t>(copy_len));
		return static_cast<int>(copy_len);
	}

	if (m_impl->peer_closed)
		return 0;

	constexpr size_t kReadChunk = 16384;
	std::vector<uint8_t>& enc_buf = m_impl->encrypted_recv_buf;

	while (m_impl->decrypted_buf.empty() && !m_impl->peer_closed)
	{
		bool need_more_data = enc_buf.empty();

		if (!need_more_data)
		{
			SecBuffer bufs[4]{};
			bufs[0].pvBuffer = enc_buf.data();
			bufs[0].cbBuffer = static_cast<unsigned long>(enc_buf.size());
			bufs[0].BufferType = SECBUFFER_DATA;
			bufs[1].BufferType = SECBUFFER_EMPTY;
			bufs[2].BufferType = SECBUFFER_EMPTY;
			bufs[3].BufferType = SECBUFFER_EMPTY;

			SecBufferDesc desc{ SECBUFFER_VERSION, 4, bufs };
			SECURITY_STATUS status = ::DecryptMessage(&m_impl->ctxt_handle, &desc, 0, nullptr);

			if (status == SEC_E_OK || status == SEC_I_CONTEXT_EXPIRED)
			{
				const uint8_t* extra_ptr = nullptr;
				size_t extra_len = 0;

				for (int i = 0; i < 4; ++i)
				{
					if (bufs[i].BufferType == SECBUFFER_DATA && bufs[i].cbBuffer > 0)
					{
						const auto* plain = static_cast<const uint8_t*>(bufs[i].pvBuffer);
						m_impl->decrypted_buf.insert(m_impl->decrypted_buf.end(), plain, plain + bufs[i].cbBuffer);
					}
					else if (bufs[i].BufferType == SECBUFFER_EXTRA && bufs[i].cbBuffer > 0)
					{
						extra_ptr = static_cast<const uint8_t*>(bufs[i].pvBuffer);
						extra_len = static_cast<size_t>(bufs[i].cbBuffer);
					}
				}

				if (extra_ptr != nullptr && extra_len > 0)
				{
					std::memmove(enc_buf.data(), extra_ptr, extra_len);
					enc_buf.resize(extra_len);
				}
				else
				{
					enc_buf.clear();
				}

				if (status == SEC_I_CONTEXT_EXPIRED)
					m_impl->peer_closed = true;
			}
			else if (status == SEC_E_INCOMPLETE_MESSAGE)
			{
				need_more_data = true;
			}
			else
			{
				set_last_error(static_cast<int>(status));
				return -1;
			}
		}

		if (need_more_data && m_impl->decrypted_buf.empty() && !m_impl->peer_closed)
		{
			uint8_t tmp[kReadChunk];
			int n = vnt_socket::receive_bytes(tmp, sizeof(tmp));
			if (n < 0)
				return -1;
			if (n == 0)
			{
				m_impl->peer_closed = true;
				break;
			}
			enc_buf.insert(enc_buf.end(), tmp, tmp + n);
		}
	}

	if (m_impl->decrypted_buf.empty())
		return 0;

	size_t copy_len = (std::min)(max_size, m_impl->decrypted_buf.size());
	std::memcpy(buffer, m_impl->decrypted_buf.data(), copy_len);
	m_impl->decrypted_buf.erase(
		m_impl->decrypted_buf.begin(),
		m_impl->decrypted_buf.begin() + static_cast<ptrdiff_t>(copy_len));

	set_last_error(0);
	return static_cast<int>(copy_len);
#else
	(void)buffer;
	(void)max_size;
	return -1;
#endif
}

__NVT_END
