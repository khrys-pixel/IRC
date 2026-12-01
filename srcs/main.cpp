#include "IrcServer.hpp"
#include <cstdlib>
#include <iostream>

volatile sig_atomic_t	g_running = 1;

// Only sets the flag: anything else (delete, cout, close) is not async-signal-safe
static void	stopServer(int sig) {
    (void)sig;
    g_running = 0;
}

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "Usage: ./ircserv <port> <password>" << std::endl;
        return 1;
    }

    int port = std::atoi(argv[1]);
    std::string password = argv[2];

    if (port <= 0 || port > 65535) {
        std::cerr << "Error: Invalid port number." << std::endl;
        return 1;
    }

    if (password.empty()) {
        std::cerr << "Error: Password cannot be empty." << std::endl;
        return 1;
    }

    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT, stopServer);
    signal(SIGQUIT, stopServer);

    // Try-catch block to handle errors in the server
    try {
        IrcServer server(port, password);
        server.run();
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}
