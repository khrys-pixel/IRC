#include "IrcServer.hpp"

IrcServer::IrcServer(int port, const std::string& password)
	: _port(port), _password(password), _listenSocketFd(-1) {
	initSocket();
	initCommands();
}

IrcServer::~IrcServer() {
	std::cout << "IRC Server shutting down..." << std::endl;
	for (size_t i = 0; i < _pollFds.size(); ++i) {
		close(_pollFds[i].fd);
	}
	for (std::map<int, Client*>::iterator it = _clients.begin(); it != _clients.end(); ++it) {
		delete it->second;
	}

	for (std::map<std::string, Channel*>::iterator it = _channels.begin(); it != _channels.end(); ++it) {
		it->second->cleanAll();
		delete it->second;
	}
	_clients.clear();
	_channels.clear();
}

void IrcServer::initSocket() {
	_listenSocketFd = socket(AF_INET, SOCK_STREAM, 0);
	if (_listenSocketFd == -1) {
		throw std::runtime_error("Failed to create socket");
	}

	int opt = 1;
	if (setsockopt(_listenSocketFd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) == -1) {
		close(_listenSocketFd);
		throw std::runtime_error("Failed to set SO_REUSEADDR");
	}

	setSocketNonBlocking(_listenSocketFd);

	memset(&_serverAddr, 0, sizeof(_serverAddr));
	_serverAddr.sin_family = AF_INET;
	_serverAddr.sin_addr.s_addr = INADDR_ANY;
	_serverAddr.sin_port = htons(_port);

	if (bind(_listenSocketFd, (struct sockaddr *)&_serverAddr, sizeof(_serverAddr)) == -1) {
		close(_listenSocketFd);
		throw std::runtime_error("Failed to bind socket");
	}

	if (listen(_listenSocketFd, SOMAXCONN) == -1) {
		close(_listenSocketFd);
		throw std::runtime_error("Failed to listen on socket");
	}

	struct pollfd listenPollFd;
	listenPollFd.fd = _listenSocketFd;
	listenPollFd.events = POLLIN;
	listenPollFd.revents = 0;
	_pollFds.push_back(listenPollFd);
}

void IrcServer::setSocketNonBlocking(int fd) {
	if (fcntl(fd, F_SETFL, O_NONBLOCK) == -1) {
		throw std::runtime_error("Failed to set socket to non-blocking");
	}
}

void IrcServer::run() {
	std::cout << "IRC Server started on port " << _port << "..." << std::endl;

	while (g_running) {
		int pollCount = poll(_pollFds.data(), _pollFds.size(), -1);

		if (pollCount == -1) {
			// Interrupted by SIGINT/SIGQUIT: check the flag, not errno
			if (!g_running)
				break;
			std::cerr << "Error: poll() failed" << std::endl;
			continue;
		}

		if (pollCount == 0) {
			continue;
		}

		// Accept first, then still serve the other ready fds
		if (_pollFds[0].revents & POLLIN) {
			acceptNewConnection();
			pollCount--;
		}

		for (size_t i = 1; i < _pollFds.size() && pollCount > 0; ++i) {
			if (_pollFds[i].revents == 0) {
				continue; 
			}

			handleClientActivity(_pollFds[i].fd, i);
			pollCount--; 
		}
	}
}

void IrcServer::acceptNewConnection() {
	struct sockaddr_in clientAddr;
	socklen_t clientAddrLen = sizeof(clientAddr);

	int clientFd = accept(_listenSocketFd, (struct sockaddr *)&clientAddr, &clientAddrLen);
	if (clientFd == -1) {
		std::cerr << "Error: accept() failed" << std::endl;
		return; 
	}

	try {
		setSocketNonBlocking(clientFd);
	} catch (const std::exception& e) {
		close(clientFd);
		std::cerr << "Failed to make new connection non-blocking: " << e.what() << std::endl;
		return;
	}

	std::cout << "New connection accepted (fd: " << clientFd << ", ip: " 
			  << inet_ntoa(clientAddr.sin_addr) << ":" << ntohs(clientAddr.sin_port) << ")" << std::endl;

	_clients[clientFd] = new Client(clientFd, inet_ntoa(clientAddr.sin_addr), ntohs(clientAddr.sin_port));

	struct pollfd clientPollFd;
	clientPollFd.fd = clientFd;
	clientPollFd.events = POLLIN;
	clientPollFd.revents = 0;
	_pollFds.push_back(clientPollFd);
}


void IrcServer::handleClientActivity(int fd, int index) {
	Client* client = _clients[fd];
	if (!client) return;

	// Socket errors
	if (_pollFds[index].revents & (POLLERR | POLLNVAL)) {
		if (_pollFds[index].revents & POLLNVAL)
			std::cerr << "POLLNVAL (fd:" << fd << ")" << std::endl;
		else if (_pollFds[index].revents & POLLERR)
			std::cerr << "POLLERR (socket broken)" << std::endl;
		disconnectClient(fd, index);
		return ;
	}

	// Incoming data
	if (_pollFds[index].revents & POLLIN) {
		char buffer[2048];
		int bytesRead = recv(fd, buffer, sizeof(buffer) - 1, 0);

		if (bytesRead <= 0) {
			std::cout << "Client (fd: " << fd << ") disconnected gracefully." << std::endl;
			disconnectClient(fd, index);
			return;
		}

		buffer[bytesRead] = '\0';
		client->addToInputBuffer(buffer);

		std::string commandString;
		while (client->getNextCommand(commandString)) {
			parseAndExecute(client, commandString);
		}

		if (_pollFds[index].revents & POLLHUP) {
			std::cout << "Client (fd: " << fd << ") disconnected gracefully." << std::endl;
			disconnectClient(fd, index);
			return;
		}
	}

	// Outgoing data
	if (_pollFds[index].revents & POLLOUT) {
		const std::string& outputBuffer = client->getOutputBuffer();
		if (!outputBuffer.empty()) {
			int bytesSent = send(fd, outputBuffer.c_str(), outputBuffer.size(), 0);
			if (bytesSent <= 0) {
				std::cerr << "send failed on fd " << fd << std::endl;
				disconnectClient(fd, index);
				return;
			}

			client->removeFromOutputBuffer(bytesSent);
		}

		// Nothing left to send: stop waiting for POLLOUT
		if (outputBuffer.empty()) {
			_pollFds[index].events &= ~POLLOUT;
		}
	}
}

void IrcServer::sendToClientBuffer(Client* client, const std::string& message) {
	if (!client)
		return;
	std::string formattedMsg = message;
	if (formattedMsg.length() < 2 || formattedMsg.substr(formattedMsg.length() - 2) != "\r\n") {
		formattedMsg += "\r\n";
	}
	client->addToOutputBuffer(formattedMsg);

	for (size_t i = 0; i < _pollFds.size(); ++i) {
		if (_pollFds[i].fd == client->getFd()) {
			_pollFds[i].events |= POLLOUT;
			break;
		}
	}
}

void    IrcServer::exitChannel(Client *cl, Channel *ch) {

	bool wasMember = ch->isChannelMember(cl);

	// If not a member, this only removes the invite
	ch->removeMember(cl->getFd());
	if (wasMember && ch->isEmpty()) {
		_channels.erase(ch->getName());
		delete ch;
	} else {
		// Last operator left: promote the first remaining member
		if (wasMember && ch->getOperators().empty())
			ch->addOperator(ch->getMembers().begin()->second);
	}
}

void IrcServer::disconnectClient(int fd, int index) {
	close(fd);
	_pollFds.erase(_pollFds.begin() + index);
	Client  *cl = findClientByFd(fd);
	if (!cl)
		return ;
	std::map<std::string, Channel*>::iterator it = _channels.begin();
	while (it != _channels.end()) {
		// exitChannel may erase it, saving the next one first
		std::map<std::string, Channel*>::iterator next = it;
		next++;
		exitChannel(cl, it->second);
		it = next;
	}
	delete _clients[fd];
	_clients.erase(fd);

}

Client	*IrcServer::findClientByNick(const std::string &nick) {
	for (std::map<int, Client*>::iterator it = _clients.begin(); it != _clients.end(); it++) {
		if (it->second->getNickname() == nick)
			return it->second;
	}
	return NULL;
}

Client  *IrcServer::findClientByFd(const int fd) {
	std::map<int, Client*>::iterator it = _clients.find(fd);
	if (it == _clients.end())
		return NULL;
	return it->second;
}

void	IrcServer::formatAndSend(Client *receiver, Client *sender, Channel *channel, const std::string &msg, const std::string &op) {
	// sender == NULL: numeric reply from the server, sent to receiver
	std::string	prefix = (sender) ? ":" + sender->getHostmask() : ":ircserv";
	std::string	target;
	if (receiver)
		target = receiver->getNickname().empty() ? "*" : receiver->getNickname();
	else
		target = channel->getName();
	std::string	fullMsg = prefix + " " + op + " " + target + msg;
	if (receiver)
		sendToClientBuffer(receiver, fullMsg);
	else {
		const std::map<int, Client*>& channelMembers = channel->getMembers();
		for (std::map<int, Client*>::const_iterator m = channelMembers.begin(); m != channelMembers.end(); ++m) {
			if (m->second != sender || (op == "MODE" || op == "KICK" || op == "TOPIC"))
				sendToClientBuffer(m->second, fullMsg);
		}
	}
}

bool	IrcServer::checkNickFormat(const std::string &s) {
	if (s.empty() || s.size() > 30)
		return false;
	if (s[0] == '#' || s[0] == '&' || s[0] == ':' || (s[0] >= '0' && s[0] <= '9'))
		return false;
	if (s.find_first_of(" ,@!*?") != std::string::npos)
		return false;
	return true;
}