// Ajuste pontual de um arquivo .ini (texto), sem mexer no resto. Código portátil e testável.
#pragma once

#include <string>

namespace kofc {

// Põe "key=value" na seção, só se a chave não existir ou estiver vazia. Devolve o texto novo
// (igual ao de entrada quando não precisa mudar). Vírgulas no valor viram ",," (o ReShade usa vírgula para listas).
std::string ini_set_if_empty(const std::string &ini, const std::string &section, const std::string &key, const std::string &value);

// Valor da chave na seção ("" se não existir)
std::string ini_get(const std::string &ini, const std::string &section, const std::string &key);

} // namespace kofc
