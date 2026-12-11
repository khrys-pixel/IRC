#ifndef IRCSERVER_HPP
# define IRCSERVER_HPP

# include <string>
# include <cstring>
# include <vector>
# include <map>
# include <set>
# include <poll.h>
# include <netinet/in.h>
# include <sys/socket.h>
# include <arpa/inet.h>
# include <unistd.h>
# include <fcntl.h>
# include <signal.h>

# include <iostream>
# include <sstream>
# include <stdexcept>

# include "Channel.hpp"
# include "Client.hpp"
# include "Replies.hpp"

// Set to 0 by the SIGINT/SIGQUIT handler (main.cpp) to stop the poll loop
extern volatile sig_atomic_t	g_running;

class IrcServer {
	private:
		int					_port;
		std::string			_password;
		int					_listenSocketFd;
		struct sockaddr_in	_serverAddr;
		
		std::vector<struct pollfd>		_pollFds;
		std::map<std::string, Channel*>	_channels;
		std::map<int, Client*>			_clients;

		// Internal helpers
		void	initSocket();
		void	setSocketNonBlocking(int fd);
		Client	*findClientByNick(const std::string &nick);
		Client	*findClientByFd(const int fd);
		bool	getInfo(Client *client, Channel **channel, Client **target, const std::string &cName, const std::string &tName, bool needOp, bool tMember, bool needTarget);
		bool	checkNickFormat(const std::string &s);

		// Event handlers
		void	executeCommand(Client *client, std::string &command, std::vector<std::string> &parameters);
		void	acceptNewConnection();
		void	handleClientActivity(int fd, int index);
		void	exitChannel(Client *cl, Channel *ch);
		void	disconnectClient(int fd, int index);

		// Command to handler function mapping
		typedef void (IrcServer::*CommandHandler)(Client* client, const std::vector<std::string>& params);
		std::map<std::string, CommandHandler> _commandMap;

		void	handlePass(Client* client, const std::vector<std::string>& params);
		void	handleNick(Client* client, const std::vector<std::string>& params);
		void	handleUser(Client* client, const std::vector<std::string>& params);
		void	handlePing(Client* client, const std::vector<std::string>& params);
		void	handleJoin(Client* client, const std::vector<std::string>& params);
		void	handlePrivmsg(Client* client, const std::vector<std::string>& params);
		void	handleChannelMsg(Client* client, const std::vector<std::string>& params);
		void	handleMode(Client* client, const std::vector<std::string>& params);
		std::string	applyChannelModes(Client* client, Channel* channel, const std::vector<std::string>& params);
		void	handleKick(Client* client, const std::vector<std::string>& params);
		void	handleInvite(Client* client, const std::vector<std::string>& params);
		void	handleTopic(Client* client, const std::vector<std::string>& params);
		void	initCommands();

	public:
		IrcServer(int port, const std::string& password);
		~IrcServer();

		void	run();
		void	parseAndExecute(Client* client, const std::string& commandString);
		void	checkAndRegister(Client* client);
		void	sendToClientBuffer(Client* client, const std::string& message);
		void	formatAndSend(Client *receiver, Client *sender, Channel *channel, const std::string &msg, const std::string &op);
};

#endif
