#include <iostream>
#include <fstream>
#include <string>
#include <netkit/tcp/async_tcp_stream.hpp>
#ifdef NETKIT_DKP
#include <ogc/system.h>
#include <gccore.h>
#endif

netkit::io::task<>
request(netkit::io::io_context& ctx) {
	netkit::socket::addr addr{"google.com", 80, netkit::socket::addr_type::hostname};
	netkit::tcp::async_tcp_stream sock(ctx, addr);

	co_await sock.connect();

	constexpr std::string_view http_request =
		"GET / HTTP/1.1\r\n"
		"Host: google.com\r\n"
		"Connection: close\r\n"
		"\r\n";

	auto write_result = co_await sock.write_all(http_request);

	if (write_result.status != netkit::stream::stream_status::success)
		throw std::runtime_error("write failed");

	std::string response;

	std::array<std::byte, 8192> buffer{};

	while (true) {
		auto received = co_await sock.read(buffer);

		if (received.status == netkit::stream::stream_status::eof)
			break;

		if (received.status != netkit::stream::stream_status::success)
			throw std::runtime_error("read failed");

		response.append(
			reinterpret_cast<const char*>(buffer.data()),
			received.bytes
		);
	}

	sock.close();

	std::cout << response;
}

int main() {
#ifdef NETKIT_DKP
	VIDEO_Init();
	WII_Initialize();

	const auto rmode = VIDEO_GetPreferredMode(nullptr);
	const auto xfb = MEM_K0_TO_K1(SYS_AllocateFramebuffer(rmode));

	console_init(xfb,20,20,rmode->fbWidth,rmode->xfbHeight,rmode->fbWidth*VI_DISPLAY_PIX_SZ);

	VIDEO_Configure(rmode);
	VIDEO_SetNextFramebuffer(xfb);
	VIDEO_SetBlack(FALSE);
	VIDEO_Flush();
	VIDEO_WaitVSync();

	if (rmode->viTVMode&VI_NON_INTERLACE) {
		VIDEO_WaitVSync();
	}
#endif

	netkit::io::io_context ctx;

	ctx.spawn(netkit::io::timeout(request(ctx), std::chrono::seconds(5), []() {
		std::cerr << "Request timeout.\n";
		std::exit(EXIT_FAILURE);
	}));

	ctx.run_until_idle();

#ifdef NETKIT_DKP
	while (true) {}
#endif

	return 0;
}
