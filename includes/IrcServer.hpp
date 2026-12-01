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

# include <cstdio>

# include "Channel.hpp"
# include "Client.hpp"

# include <stdio.h> //REMOVE LATER

// Set to 0 by the SIGINT/SIGQUIT handler (main.cpp) to stop the poll loop
extern volatile sig_atomic_t	g_running;

# define ERR_NOSUCHNICK_CODE ":ircserv 401 "
# define ERR_NOSUCHNICK_MSG " :No such nick/channel"
# define ERR_NOSUCHCHANNEL_CODE ":ircserv 403 "
# define ERR_NOSUCHCHANNEL_MSG " :No such channel"
# define ERR_USERNOTINCHANNEL_CODE ":ircserv 441 "
# define ERR_USERNOTINCHANNEL_MSG " :They aren't on that channel"
# define ERR_NEEDMOREPARAMS_CODE ":ircserv 461 "
# define ERR_NEEDMOREPARAMS_MSG " :Not enough parameters"
# define ERR_NOPRIVILEGES_CODE ":ircserv 481 "
# define ERR_NOPRIVILEGES_MSG " :Permission Denied - You're not an operator"
# define ERR_CHANOPRIVSNEEDED_CODE ":ircserv 482 "
# define ERR_CHANOPRIVSNEEDED_MSG " :You're not channel operator"
# define ERR_UNKNOWNMODE_CODE ":ircserv 472 "
# define ERR_UNKNOWNMODE_MSG " :is unknown mode char to me"
# define RPL_INVITING_CODE ":ircserv 341 "
# define RPL_NOTOPIC_CODE ":ircserv 331 "
# define RPL_NOTOPIC_MSG " :No topic is set"
# define RPL_TOPIC_CODE ":ircserv 332 "
# define RPL_CHANNELMODEIS_CODE ":ircserv 324 "
# define ERR_UNKNOWNCOMMAND_CODE ":ircserv 421 "
# define ERR_UNKNOWNCOMMAND_MSG " :Unknown command"
# define ERR_CANNOTSENDTOCHAN_CODE ":ircserv 404 "
# define ERR_CANNOTSENDTOCHAN_MSG " :Cannot send to channel"
# define ERR_NORECIPIENT_CODE ":ircserv 411 "
# define ERR_NORECIPIENT_MSG " :No recipient given (PRIVMSG)"
# define ERR_NOTEXTTOSEND_CODE ":ircserv 412 "
# define ERR_NOTEXTTOSEND_MSG " :No text to send"
# define ERR_ERRONEUSNICKNAME_CODE ":ircserv 432 "
# define ERR_ERRONEUSNICKNAME_MSG " :Erroneous nickname"
# define ERR_NICKINUSE_CODE ":ircserv 433 "
# define ERR_NICKINUSE_MSG " :Nickname is already in use"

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
		void	formatAndSend(Client *reciever, Client *sender, Channel *channel, const std::string &msg, const std::string &op);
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
};

#endif
