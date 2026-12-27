#include "safetyerrors.h"
#include "safefiles.h"

#include <QCoreApplication>
#include <QFile>
#include <cerrno>

namespace SafetyErrors {
namespace {
struct Entry { const char *key; const char *source; };
constexpr Entry messages[] = {
    {"incomplete replacement not committed", QT_TRANSLATE_NOOP("SafetyErrors", "A substituição incompleta não foi aplicada; o destino anterior foi preservado.")},
    {"atomic commit", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível concluir a substituição atômica.")},
    {"cannot verify mount boundary", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível verificar o limite do volume.")},
    {"chmod", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível preservar as permissões.")},
    {"create parent directory", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível criar a pasta de destino.")},
    {"create temporary directory", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível criar a pasta temporária.")},
    {"create trash directory", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível criar a pasta da lixeira.")},
    {"destination already exists", QT_TRANSLATE_NOOP("SafetyErrors", "O destino já existe.")},
    {"destination changed", QT_TRANSLATE_NOOP("SafetyErrors", "O destino foi alterado durante a operação.")},
    {"destination copied; source/recovery retained at", QT_TRANSLATE_NOOP("SafetyErrors", "O destino foi copiado, mas a origem ou os dados de recuperação foram mantidos em «%1».")},
    {"destination is inside source", QT_TRANSLATE_NOOP("SafetyErrors", "Não é possível colocar uma pasta dentro dela mesma.")},
    {"destination published; recovery retained at", QT_TRANSLATE_NOOP("SafetyErrors", "O destino foi concluído; os dados de recuperação foram mantidos em «%1».")},
    {"directory changed during removal", QT_TRANSLATE_NOOP("SafetyErrors", "A pasta foi alterada durante a exclusão.")},
    {"dup directory", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível acessar a pasta para leitura.")},
    {"fdopendir", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível ler a pasta.")},
    {"file changed during removal", QT_TRANSLATE_NOOP("SafetyErrors", "O arquivo foi alterado durante a exclusão.")},
    {"fstat", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível verificar os atributos do item.")},
    {"fstatat", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível verificar os atributos do caminho.")},
    {"fsync", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível sincronizar os dados com o disco.")},
    {"getrandom", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível gerar um identificador temporário seguro.")},
    {"invalid absolute path", QT_TRANSLATE_NOOP("SafetyErrors", "Caminho absoluto inválido.")},
    {"invalid item name", QT_TRANSLATE_NOOP("SafetyErrors", "Nome do item inválido.")},
    {"invalid path component", QT_TRANSLATE_NOOP("SafetyErrors", "O caminho contém um componente inválido.")},
    {"link target too long", QT_TRANSLATE_NOOP("SafetyErrors", "O destino do link simbólico é longo demais.")},
    {"link timestamps", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível preservar as datas do link simbólico.")},
    {"mount changed", QT_TRANSLATE_NOOP("SafetyErrors", "O volume foi alterado durante a operação.")},
    {"move", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível mover o item.")},
    {"operation crosses a mount point", QT_TRANSLATE_NOOP("SafetyErrors", "A operação atravessa um ponto de montagem.")},
    {"read", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível ler o arquivo.")},
    {"read trash record", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível ler o registro da lixeira.")},
    {"readdir", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível enumerar o conteúdo da pasta.")},
    {"readlink", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível ler o link simbólico.")},
    {"remove directory", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível excluir a pasta.")},
    {"remove file", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível excluir o arquivo.")},
    {"remove trash record", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível excluir o registro da lixeira.")},
    {"rename", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível renomear o item.")},
    {"replacement contains source", QT_TRANSLATE_NOOP("SafetyErrors", "O destino a substituir contém a origem.")},
    {"resolve directory", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível resolver o caminho da pasta.")},
    {"secure trash directory", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível proteger as permissões da lixeira.")},
    {"size overflow", QT_TRANSLATE_NOOP("SafetyErrors", "O tamanho dos itens excede o limite suportado.")},
    {"source and destination refer to the same object", QT_TRANSLATE_NOOP("SafetyErrors", "A origem e o destino são o mesmo item.")},
    {"source changed", QT_TRANSLATE_NOOP("SafetyErrors", "O item de origem foi alterado.")},
    {"source changed during copy", QT_TRANSLATE_NOOP("SafetyErrors", "A origem foi alterada durante a cópia.")},
    {"source changed; original retained", QT_TRANSLATE_NOOP("SafetyErrors", "A origem foi alterada; o original foi preservado.")},
    {"source directory changed during copy", QT_TRANSLATE_NOOP("SafetyErrors", "A pasta de origem foi alterada durante a cópia.")},
    {"source disappeared", QT_TRANSLATE_NOOP("SafetyErrors", "A origem desapareceu durante a operação.")},
    {"source grew during copy", QT_TRANSLATE_NOOP("SafetyErrors", "O arquivo de origem aumentou durante a cópia.")},
    {"source no longer exists", QT_TRANSLATE_NOOP("SafetyErrors", "O item de origem não existe mais.")},
    {"stage mkdir", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível criar a área temporária segura.")},
    {"staging directory changed", QT_TRANSLATE_NOOP("SafetyErrors", "A pasta temporária foi alterada durante a operação.")},
    {"symlink", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível criar o link simbólico.")},
    {"temporary chmod", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível ajustar as permissões temporárias.")},
    {"timestamps", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível preservar as datas do item.")},
    {"trash record too large", QT_TRANSLATE_NOOP("SafetyErrors", "O registro da lixeira é grande demais.")},
    {"unsafe trash directory parent", QT_TRANSLATE_NOOP("SafetyErrors", "O caminho da pasta superior da lixeira não é seguro.")},
    {"unsafe trash directory permissions or symlink", QT_TRANSLATE_NOOP("SafetyErrors", "A raiz da lixeira tem permissões inseguras, proprietário incorreto ou é um link simbólico.")},
    {"unsafe trash child directory", QT_TRANSLATE_NOOP("SafetyErrors", "A pasta interna da lixeira não é um diretório seguro pertencente ao usuário atual.")},
    {"unsafe trash mount boundary", QT_TRANSLATE_NOOP("SafetyErrors", "A estrutura da lixeira atravessa um limite de montagem ou volume.")},
    {"trash directory missing", QT_TRANSLATE_NOOP("SafetyErrors", "A pasta da lixeira não existe.")},
    {"unsafe trash record", QT_TRANSLATE_NOOP("SafetyErrors", "O registro da lixeira não é seguro.")},
    {"unsafe trash records directory", QT_TRANSLATE_NOOP("SafetyErrors", "A pasta de registros da lixeira não é segura.")},
    {"unsupported special file", QT_TRANSLATE_NOOP("SafetyErrors", "Este tipo de arquivo especial não é suportado.")},
    {"write", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível gravar os dados.")},
    {"create recovery marker", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível criar o registro de recuperação.")},
    {"create temporary file", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível criar o arquivo temporário.")},
    {"create trash record", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível criar o registro da lixeira.")},
    {"dup", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível duplicar o identificador do arquivo.")},
    {"open directory", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível abrir a pasta.")},
    {"open parent", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível abrir a pasta superior.")},
    {"open restore parent", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível abrir uma pasta para restauração.")},
    {"open root", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível abrir a raiz do sistema de arquivos.")},
    {"open source", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível abrir o item de origem.")},
    {"open temporary directory", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível abrir a pasta temporária.")},
    {"open trash member", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível acessar o item da lixeira.")},
    {"stage open", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível abrir a área temporária segura.")},
    {"invalid NUL in trash record", QT_TRANSLATE_NOOP("SafetyErrors", "O registro da lixeira contém um caractere inválido.")},
    {"invalid XDG data directory", QT_TRANSLATE_NOOP("SafetyErrors", "A pasta de dados do usuário é inválida.")},
    {"invalid file name encoding", QT_TRANSLATE_NOOP("SafetyErrors", "A codificação do nome do arquivo é inválida.")},
    {"invalid percent encoding", QT_TRANSLATE_NOOP("SafetyErrors", "O registro da lixeira contém uma codificação de caminho inválida.")},
    {"invalid trashinfo date", QT_TRANSLATE_NOOP("SafetyErrors", "A data de exclusão no registro da lixeira é inválida.")},
    {"invalid trashinfo header", QT_TRANSLATE_NOOP("SafetyErrors", "O cabeçalho do registro da lixeira é inválido.")},
    {"missing or invalid trashinfo fields", QT_TRANSLATE_NOOP("SafetyErrors", "O registro da lixeira contém campos ausentes ou inválidos.")},
    {"no secure trash on source volume", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi encontrada uma lixeira segura no volume de origem.")},
    {"no unique trash name", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível gerar um nome único na lixeira.")},
    {"source overlaps trash storage", QT_TRANSLATE_NOOP("SafetyErrors", "A origem coincide com a estrutura de armazenamento da lixeira.")},
    {"trash origin outside its volume", QT_TRANSLATE_NOOP("SafetyErrors", "O caminho original do item está fora do volume da lixeira.")},
    {"trash origin overlaps trash storage", QT_TRANSLATE_NOOP("SafetyErrors", "O caminho original coincide com a estrutura da lixeira.")},
    {"unsafe trash record name", QT_TRANSLATE_NOOP("SafetyErrors", "O nome do registro da lixeira não é seguro.")},
    {"unsafe trash structure", QT_TRANSLATE_NOOP("SafetyErrors", "A estrutura da lixeira não é segura.")},
    {"archive compression failed", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível compactar os itens.")},
    {"archive extraction failed", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível extrair o arquivo.")},
    {"cannot create extraction directory", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível criar a pasta de extração.")},
    {"cannot create private archive staging directory", QT_TRANSLATE_NOOP("SafetyErrors", "Não foi possível criar a área temporária privada para compactação ou extração.")},
    {"destination changed during extraction", QT_TRANSLATE_NOOP("SafetyErrors", "O destino foi alterado durante a extração.")},
    {"destination is in trash", QT_TRANSLATE_NOOP("SafetyErrors", "Não é possível copiar ou mover itens diretamente para a estrutura interna da lixeira.")},
    {"no available archive name", QT_TRANSLATE_NOOP("SafetyErrors", "Não há um nome disponível para o arquivo compactado.")},
    {"no available destination name", QT_TRANSLATE_NOOP("SafetyErrors", "Não há um nome disponível no destino.")},
    {"not a safe trash member", QT_TRANSLATE_NOOP("SafetyErrors", "O item não pertence a uma lixeira segura.")},
    {"overlapping source selection", QT_TRANSLATE_NOOP("SafetyErrors", "A seleção contém pastas e itens sobrepostos.")},
    {"restore requires a safe top-level trash item", QT_TRANSLATE_NOOP("SafetyErrors", "O item deve estar na raiz de uma lixeira segura para ser restaurado.")},
    {"sources are not in the same directory", QT_TRANSLATE_NOOP("SafetyErrors", "Os itens de origem não estão na mesma pasta.")},
    {"unsafe trash operation", QT_TRANSLATE_NOOP("SafetyErrors", "A operação não é permitida na estrutura da lixeira.")},
    {"unsafe trash path", QT_TRANSLATE_NOOP("SafetyErrors", "O caminho do item da lixeira não é seguro.")},
    {"use Restore", QT_TRANSLATE_NOOP("SafetyErrors", "Use a opção Restaurar para retirar itens da lixeira.")},
};

QString systemMessage(int error)
{
    switch (error) {
    case EACCES: return QCoreApplication::translate("SafetyErrors", "Acesso negado.");
    case EPERM: return QCoreApplication::translate("SafetyErrors", "Operação não permitida.");
    case ENOENT: return QCoreApplication::translate("SafetyErrors", "Arquivo ou pasta inexistente.");
    case EEXIST: return QCoreApplication::translate("SafetyErrors", "O item já existe.");
    case ENOSPC: return QCoreApplication::translate("SafetyErrors", "Espaço insuficiente no disco.");
    case EDQUOT: return QCoreApplication::translate("SafetyErrors", "Cota de disco excedida.");
    case EIO: return QCoreApplication::translate("SafetyErrors", "Erro de entrada ou saída.");
    case EROFS: return QCoreApplication::translate("SafetyErrors", "Sistema de arquivos somente leitura.");
    case EXDEV: return QCoreApplication::translate("SafetyErrors", "Os itens estão em volumes diferentes.");
    case ENOTDIR: return QCoreApplication::translate("SafetyErrors", "O caminho não é uma pasta.");
    case EISDIR: return QCoreApplication::translate("SafetyErrors", "O caminho é uma pasta.");
    case ELOOP: return QCoreApplication::translate("SafetyErrors", "Limite de links simbólicos excedido.");
    case ENOTEMPTY: return QCoreApplication::translate("SafetyErrors", "A pasta não está vazia.");
    case EBUSY: return QCoreApplication::translate("SafetyErrors", "O item ou dispositivo está em uso.");
    case EINVAL: return QCoreApplication::translate("SafetyErrors", "Parâmetro inválido.");
    case ENAMETOOLONG: return QCoreApplication::translate("SafetyErrors", "Nome ou caminho longo demais.");
    case EOPNOTSUPP: return QCoreApplication::translate("SafetyErrors", "Operação não suportada pelo sistema de arquivos.");
    case ENOSYS: return QCoreApplication::translate("SafetyErrors", "Operação não implementada pelo sistema.");
    case EMFILE: return QCoreApplication::translate("SafetyErrors", "Limite de arquivos abertos excedido.");
    case ENFILE: return QCoreApplication::translate("SafetyErrors", "Limite de arquivos abertos do sistema excedido.");
    case ENOMEM: return QCoreApplication::translate("SafetyErrors", "Memória insuficiente.");
    case EINTR: return QCoreApplication::translate("SafetyErrors", "Operação interrompida.");
    case EOVERFLOW: return QCoreApplication::translate("SafetyErrors", "Limite de tamanho excedido.");
    default: return QCoreApplication::translate("SafetyErrors", "Erro do sistema (%1).").arg(error);
    }
}
} // namespace

QString specialType(mode_t mode)
{
    if (S_ISFIFO(mode)) return QCoreApplication::translate("SafetyErrors", "FIFO (pipe nomeado)");
    if (S_ISSOCK(mode)) return QCoreApplication::translate("SafetyErrors", "Socket Unix");
    if (S_ISCHR(mode)) return QCoreApplication::translate("SafetyErrors", "Dispositivo de caracteres");
    if (S_ISBLK(mode)) return QCoreApplication::translate("SafetyErrors", "Dispositivo de blocos");
    return QCoreApplication::translate("SafetyErrors", "Tipo especial desconhecido (%1)").arg(mode & S_IFMT, 0, 8);
}
QString message(const std::exception &error)
{
    if (const auto *e = dynamic_cast<const SafeFiles::SpecialFile *>(&error))
        return QCoreApplication::translate("SafetyErrors", "Arquivo especial não suportado: %1 (%2).")
            .arg(QFile::decodeName(QByteArray::fromStdString(e->detail())), specialType(e->mode()));
    if (const auto *e = dynamic_cast<const SafeFiles::Error *>(&error)) {
        for (const auto &entry : messages) {
            if (e->key() != entry.key) continue;
            QString translated = QCoreApplication::translate("SafetyErrors", entry.source);
            // Preserve the recovery location and the operating-system error
            // number, but not untranslated diagnostic/strerror strings.
            if (e->systemError())
                translated = QCoreApplication::translate("SafetyErrors", "%1 %2").arg(translated, systemMessage(e->systemError()));
            else if (!e->detail().empty())
                translated = translated.arg(QFile::decodeName(QByteArray::fromStdString(e->detail())));
            if (!e->path().empty()) translated += QCoreApplication::translate("SafetyErrors", " Caminho: %1").arg(QFile::decodeName(QByteArray::fromStdString(e->path())));
            return translated;
        }
    }
    return QCoreApplication::translate("SafetyErrors", "Ocorreu um erro inesperado na operação de arquivos.");
}
} // namespace SafetyErrors
