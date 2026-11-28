// Testes unitarios do nucleo do visualizador (sem OpenGL / janela).
// Executar: "make testes" (Linux/Docker) ou scripts\windows.ps1 -Acao testes.

#include "ArquivoOBJ.h"
#include "Caminhos.h"
#include "CoordenadasTextura.h"
#include "Imagem.h"
#include "Malha.h"
#include "OrdenacaoProfundidade.h"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <string>
#include <vector>

namespace {

int verificacoes = 0;
int falhas = 0;
std::string testeAtual;

void checar(bool condicao, const std::string& descricao)
{
    ++verificacoes;
    if (!condicao) {
        ++falhas;
        std::cout << "  [FALHOU] " << testeAtual << ": " << descricao << '\n';
    }
}

bool perto(double a, double b, double eps = 1e-5)
{
    return std::fabs(a - b) <= eps;
}

bool perto(const Vetor3& a, const Vetor3& b, double eps = 1e-5)
{
    return perto(a.x, b.x, eps) && perto(a.y, b.y, eps) && perto(a.z, b.z, eps);
}

std::string arquivoTemporario(const std::string& nome, const std::string& conteudo)
{
    const std::string caminho = juntarCaminho(caminhoDoProjeto("build"), nome);
    std::ofstream(caminho) << conteudo;
    return caminho;
}

// Cubo unitario [-1, 1]^3 com faces quadradas (testa triangulacao e normais).
const char* CUBO_OBJ =
    "# cubo\n"
    "v -1 -1 -1\nv 1 -1 -1\nv 1 1 -1\nv -1 1 -1\n"
    "v -1 -1 1\nv 1 -1 1\nv 1 1 1\nv -1 1 1\n"
    "vt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\n"
    "vn 0 0 1\n"
    "f 5/1/1 6/2/1 7/3/1 8/4/1\n"   // +Z
    "f 2/1 1/2 4/3 3/4\n"           // -Z
    "f 6/1 2/2 3/3 7/4\n"           // +X
    "f 1/1 5/2 8/3 4/4\n"           // -X
    "f 8//1 7//1 3//1 4//1\n"       // +Y (formato v//vn)
    "f -8/-4 -7/-3 -3/-2 -4/-1\n";  // -Y (indices negativos: 1 2 6 5)

void testeLeituraOBJ()
{
    Malha m;
    std::string msg;
    checar(carregarObj(arquivoTemporario("teste_cubo.obj", CUBO_OBJ), m, msg), "carrega cubo: " + msg);
    checar(m.vertices.size() == 8 && m.triangulos.size() == 12, "quadrilateros triangulados (12 triangulos)");
    checar(m.coordTextura.size() == 4, "vt lidos");
    checar(!m.possuiCoordTextura(), "faces v//vn sem vt => malha sem vt completo");
    checar(m.triangulos[10].v[0] == 0 && m.triangulos[10].v[1] == 1 && m.triangulos[10].v[2] == 5 &&
               m.triangulos[10].vt[0] == 0,
           "indices negativos resolvidos");
    checar(perto(m.minimo, Vetor3(-1, -1, -1)) && perto(m.maximo, Vetor3(1, 1, 1)), "caixa envolvente");
    checar(perto(m.raio(), std::sqrt(3.0)), "raio da esfera envolvente");

    // Normais por face apontam para fora do cubo.
    bool todasParaFora = true;
    for (std::size_t f = 0; f < m.triangulos.size(); ++f) {
        const Triangulo& t = m.triangulos[f];
        const Vetor3 c = (m.vertices[t.v[0]] + m.vertices[t.v[1]] + m.vertices[t.v[2]]) * (1.0f / 3);
        todasParaFora = todasParaFora && produtoEscalar(m.normaisFace[f], c) > 0.0f &&
                        perto(m.normaisFace[f].comprimento(), 1.0);
    }
    checar(todasParaFora, "normais de face unitarias e para fora (flat)");

    // Normal media no canto (1,1,1) = media das 3 faces = (1,1,1)/sqrt(3).
    const float k = 1.0f / std::sqrt(3.0f);
    checar(perto(m.normaisVertice[6], Vetor3(k, k, k), 1e-4), "normal media por vertice (smooth)");

    Malha erro;
    checar(!carregarObj(arquivoTemporario("teste_erro.obj", "v 0 0 0\nv 1 0 0\nf 1 2 9\n"), erro, msg) &&
               msg.find("linha 3") != std::string::npos,
           "indice invalido gera erro com numero da linha");
    checar(!carregarObj(caminhoDoProjeto("build/nao_existe.obj"), erro, msg), "arquivo inexistente gera erro");

    Malha bomComentario;
    const char* objBom = "\xEF\xBB\xBFv 0 0 0 # p0\nv 1 0 0\nv 0 1 0\nf 1 2 3 # face\n";
    checar(carregarObj(arquivoTemporario("teste_bom.obj", objBom), bomComentario, msg) &&
               bomComentario.triangulos.size() == 1,
           "aceita BOM UTF-8 e comentarios inline");
}

void testeCosturaUV()
{
    // Duas faces com vertices duplicados (mesma posicao, vt diferentes):
    // a normal suave deve ser compartilhada.
    const char* obj =
        "v 0 0 0\nv 1 0 0\nv 0 1 0\nv 1 0 0\nv 0 1 0\nv 1 1 0.5\n"
        "vt 0 0\nvt 1 0\nvt 0 1\n"
        "f 1/1 2/2 3/3\nf 4/1 6/2 5/3\n";
    Malha m;
    std::string msg;
    checar(carregarObj(arquivoTemporario("teste_costura.obj", obj), m, msg), "carrega malha com costura");
    checar(m.possuiCoordTextura(), "malha com vt em todos os cantos");
    checar(perto(m.normaisVertice[1], m.normaisVertice[3]), "vertices duplicados compartilham a normal media");
}

void testeCoordenadasTextura()
{
    Malha m;
    std::string msg;
    carregarObj(caminhoDoProjeto("modelos/bule.obj"), m, msg);

    GeradorUV usado = GeradorUV::ArquivoOBJ;
    const auto esfericas = gerarCoordenadasTextura(m, GeradorUV::ArquivoOBJ, &usado);
    checar(usado == GeradorUV::Esferica, "sem vt: ArquivoOBJ recai na projecao esferica");
    checar(esfericas.size() == m.triangulos.size() * 3, "uma coordenada por canto");

    bool semRasgo = true;
    for (std::size_t t = 0; t < m.triangulos.size(); ++t) {
        float mn = 10, mx = -10;
        for (int k = 0; k < 3; ++k) {
            mn = std::min(mn, esfericas[t * 3 + k].u);
            mx = std::max(mx, esfericas[t * 3 + k].u);
            semRasgo = semRasgo && esfericas[t * 3 + k].v >= -1e-4f && esfericas[t * 3 + k].v <= 1.0001f;
        }
        semRasgo = semRasgo && (mx - mn) <= 0.5f;
    }
    checar(semRasgo, "esferica: v em [0,1] e costura corrigida (nenhum triangulo atravessa a textura)");

    const auto planares = gerarCoordenadasTextura(m, GeradorUV::Planar, &usado);
    bool noIntervalo = usado == GeradorUV::Planar;
    for (const Vetor2& uv : planares) {
        noIntervalo = noIntervalo && uv.u >= -1e-4f && uv.u <= 1.0001f && uv.v >= -1e-4f && uv.v <= 1.0001f;
    }
    checar(noIntervalo, "planar: coordenadas em [0,1]");

    const auto cilindricas = gerarCoordenadasTextura(m, GeradorUV::Cilindrica, &usado);
    checar(usado == GeradorUV::Cilindrica && cilindricas.size() == planares.size(), "cilindrica gerada");

    Malha spot;
    carregarObj(caminhoDoProjeto("modelos/spot.obj"), spot, msg);
    const auto doArquivo = gerarCoordenadasTextura(spot, GeradorUV::ArquivoOBJ, &usado);
    const Triangulo& t0 = spot.triangulos[0];
    checar(usado == GeradorUV::ArquivoOBJ &&
               perto(doArquivo[0].u, spot.coordTextura[t0.vt[0]].u) &&
               perto(doArquivo[0].v, spot.coordTextura[t0.vt[0]].v),
           "com vt: coordenadas do arquivo sao usadas");
}

void testeModelos()
{
    Malha bule, spot;
    std::string msg;
    checar(carregarObj(caminhoDoProjeto("modelos/bule.obj"), bule, msg), "carrega modelos/bule.obj");
    checar(bule.triangulos.size() >= 1600, "malha principal com >= 1600 triangulos (" +
                                               std::to_string(bule.triangulos.size()) + ")");
    checar(carregarObj(caminhoDoProjeto("modelos/spot.obj"), spot, msg), "carrega modelos/spot.obj");
    checar(spot.possuiCoordTextura() && spot.triangulos.size() >= 1600, "spot.obj possui vt");
    checar(nomeArquivo(spot.arquivoTextura) == "spot.png", "textura associada (spot.png) encontrada");
}

void testeOrdenacao()
{
    // Tres triangulos em z = -1, -5 e -3 (camera na origem olhando para -z).
    std::vector<float> pos;
    for (float z : {-1.0f, -5.0f, -3.0f}) {
        const float tri[9] = {0, 0, z, 1, 0, z, 0, 1, z};
        pos.insert(pos.end(), tri, tri + 9);
    }

    double identidade[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    std::vector<unsigned int> indices;
    ordenarTriangulosPorProfundidade(pos, identidade, indices);
    checar(indices.size() == 9 && indices[0] == 3 && indices[3] == 6 && indices[6] == 0,
           "triangulos ordenados do mais distante ao mais proximo");

    // Camera girada 180 graus em Y: a ordem se inverte.
    double girada[16] = {-1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1};
    ordenarTriangulosPorProfundidade(pos, girada, indices);
    checar(indices[0] == 0 && indices[6] == 3, "ordenacao depende da camera");
}

void testeImagens()
{
    Imagem img;
    std::string msg;
    checar(carregarImagem(caminhoDoProjeto("texturas/madeira.jpg"), img, msg) && img.largura > 0, "carrega .jpg");
    checar(carregarImagem(caminhoDoProjeto("texturas/xadrez.bmp"), img, msg) && img.largura > 0, "carrega .bmp");
    // Linha 0 = base da imagem (convencao OpenGL): a faixa vermelha do topo
    // do xadrez deve estar na ultima linha.
    checar(img.pixel(img.largura / 2, img.altura - 1)[0] > 150 && img.pixel(img.largura / 2, img.altura - 1)[2] < 100,
           "imagem invertida verticalmente para o OpenGL");
    checar(carregarImagem(caminhoDoProjeto("texturas/marmore.png"), img, msg) && img.largura > 0, "carrega .png");
    checar(!carregarImagem(caminhoDoProjeto("texturas/nao_existe.png"), img, msg), "imagem inexistente gera erro");

    const Imagem ambiente = gerarMapaAmbienteEstudio(64);
    const std::string saida = juntarCaminho(caminhoDoProjeto("build"), "teste_ambiente.png");
    Imagem relida;
    checar(salvarPNG(saida, ambiente) && carregarImagem(saida, relida, msg) &&
               relida.largura == 64 && relida.rgba == ambiente.rgba,
           "mapa de ambiente gerado e PNG salvo/relido sem perdas");

    checar(ehArquivoOBJ("a/b/Modelo.OBJ") && !ehArquivoOBJ("x.png"), "filtro de extensao de modelos");
    checar(ehImagemSuportada("x.JPEG") && ehImagemSuportada("x.bmp") && ehImagemSuportada("x.png") &&
               !ehImagemSuportada("x.obj"),
           "filtro de extensao de imagens");
}

}

int main(int, char** argv)
{
    definirExecutavel(argv[0]);
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(caminhoDoProjeto("build")), ec);

    const std::vector<std::pair<const char*, std::function<void()>>> testes = {
        {"Leitura de OBJ e normais", testeLeituraOBJ},
        {"Normais em costuras de UV", testeCosturaUV},
        {"Coordenadas de textura", testeCoordenadasTextura},
        {"Modelos do projeto", testeModelos},
        {"Ordenacao por profundidade", testeOrdenacao},
        {"Imagens e filtros", testeImagens},
    };

    for (const auto& [nome, funcao] : testes) {
        testeAtual = nome;
        const int falhasAntes = falhas;
        funcao();
        std::cout << (falhas == falhasAntes ? "[OK]     " : "[FALHOU] ") << nome << '\n';
    }

    std::cout << "\n" << verificacoes << " verificacoes, " << falhas << " falha(s)\n";
    return falhas == 0 ? 0 : 1;
}
