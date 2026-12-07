TEMPLATE = subdirs
CONFIG += ordered

SUBDIRS = chatshared chatserver chatclient protocol_tests server_tests client_tests

chatserver.depends = chatshared
chatclient.depends = chatshared
protocol_tests.depends = chatshared
server_tests.depends = chatshared
client_tests.depends = chatshared

protocol_tests.file = tests/protocol_tests/protocol_tests.pro
server_tests.file   = tests/server_tests/server_tests.pro
client_tests.file   = tests/client_tests/client_tests.pro
