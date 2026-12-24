// ===================================================================
// armario.html: mostra as 9 gavetas (verde = livre, vermelho = ocupada)
// conforme os leitores RFID. O usuário clica nas gavetas com peça que quer
// retirar e em "Trazer": o braço leva cada peça até o ponto de entrega
// (gavetas na ordem 1 a 9). A retirada roda no ESP32; esta página só
// inicia, para e acompanha.
// ===================================================================
document.addEventListener("DOMContentLoaded", () => {
 
    const gavetas = document.querySelectorAll(".armario .posicoes");
    const btnTrazer = document.getElementById("bnt-trazer");
    const btnParar = document.getElementById("bnt-parar");
    const statusEl = document.getElementById("status-processo");
 
    const selecionadas = new Set();   // ex.: "posicao_3", "posicao_5"
    let ultimosDados = {};            // última resposta de /obter-posicoes
    let processoAtivo = false;        // true enquanto a retirada (desta página) está rodando
    let outroProcesso = false;        // true enquanto o ESP32 está guardando (página Processo)
    let timerStatus = null;
 
    const MOTIVOS = {
        concluido: "Retirada concluída.",
        parado_pelo_usuario: "Retirada parada. O braço voltou para a HOME.",
        sem_peca_selecionada: "As gavetas escolhidas estão sem peça.",
        pose_peca_indefinida: "A gaveta escolhida não tem POSE_PECA definida no código."
    };
 
    function mostrarStatus(texto) {
        if (statusEl) statusEl.textContent = texto;
    }
 
    // Trava/destrava o botão Trazer (Parar fica sempre ativo)
    function bloquearControles(bloquear) {
        if (!btnTrazer) return;
        btnTrazer.style.opacity = bloquear ? "0.5" : "1";
        btnTrazer.style.pointerEvents = bloquear ? "none" : "auto";
    }
 
    function limparSelecao() {
        selecionadas.clear();
        gavetas.forEach(g => g.classList.remove("posicao-ativa"));
    }
 
    // ---------- Cores conforme o RFID ----------
    function atualizarCores() {
        if (document.hidden) return;   // aba em segundo plano: não consulta o ESP32
 
        fetch('/obter-posicoes')
            .then(res => res.json())
            .then(dados => {
                if (!dados) return;
                ultimosDados = dados;
 
                gavetas.forEach(el => {
                    const info = dados[el.id];
                    if (!info) return;
                    el.classList.remove("livre", "ocupada");
                    el.classList.add(info.ocupado === true ? "ocupada" : "livre");
                });
            })
            .catch(err => console.log("Erro ao obter dados do ESP32:", err));
    }
 
    atualizarCores();
    setInterval(atualizarCores, 3000);
 
    // ---------- Escolher as gavetas (clique marca / desmarca) ----------
    gavetas.forEach(el => {
        el.addEventListener("click", () => {
            if (processoAtivo || outroProcesso) return;   // travado durante o processo
 
            if (selecionadas.has(el.id)) {
                selecionadas.delete(el.id);
                el.classList.remove("posicao-ativa");
                return;
            }
 
            const info = ultimosDados[el.id];
            if (!info) return;   // ainda sem dados do ESP32
            if (info.leitor_ok === false) {
                alert("O leitor desta gaveta não está respondendo.");
                return;
            }
            if (info.ocupado !== true) {
                alert("Esta gaveta está livre: não há peça para trazer.");
                return;
            }
 
            selecionadas.add(el.id);
            el.classList.add("posicao-ativa");
        });
    });
 
    // ---------- Acompanhamento do processo ----------
    function consultarStatusProcesso() {
        clearTimeout(timerStatus);
 
        fetch('/status-processo')
            .then(res => res.json())
            .then(d => {
                const tipo = d.tipo || "guardar";
 
                // Outro processo (guardar peças) ocupando o braço
                if (d.ativo && tipo !== "retirar") {
                    outroProcesso = true;
                    bloquearControles(true);
                    mostrarStatus("Guardando peças (página Processo). Aguarde terminar.");
                    timerStatus = setTimeout(consultarStatusProcesso, 1500);
                    return;
                }
                if (!d.ativo && outroProcesso) {
                    outroProcesso = false;
                    bloquearControles(false);
                    mostrarStatus("");
                    return;
                }
 
                if (d.ativo) {
                    processoAtivo = true;
                    bloquearControles(true);
                    let texto = d.etapa;
                    if (d.gaveta > 0) texto += " (gaveta " + d.gaveta + ")";
                    texto += " — entregues " + d.retiradas;
                    if (d.parando) texto += ". Parando após a peça atual...";
                    mostrarStatus(texto);
                    timerStatus = setTimeout(consultarStatusProcesso, 1000);
                } else if (processoAtivo) {
                    // acabou de terminar
                    processoAtivo = false;
                    bloquearControles(false);
                    limparSelecao();
 
                    let texto = MOTIVOS[d.motivo] || "Retirada finalizada.";
                    texto += " Entregues: " + d.retiradas + ".";
                    if (d.puladas > 0) {
                        texto += " " + d.puladas + (d.puladas === 1 ? " gaveta escolhida estava" : " gavetas escolhidas estavam") + " sem peça e foi ignorada.";
                    }
                    if (d.motivo !== "concluido" && d.motivo !== "parado_pelo_usuario") {
                        alert(texto);
                    }
                    mostrarStatus(texto);
                }
            })
            .catch(() => {
                if (processoAtivo || outroProcesso) timerStatus = setTimeout(consultarStatusProcesso, 2000);
            });
    }
 
    // Se a página for recarregada com um processo em andamento, volta a acompanhar
    consultarStatusProcesso();
 
    // ---------- Botão "Trazer" ----------
    if (btnTrazer) {
        btnTrazer.addEventListener("click", () => {
            if (processoAtivo || outroProcesso) return;
            if (selecionadas.size === 0) {
                alert("Escolha pelo menos uma gaveta com peça.");
                return;
            }
 
            // "posicao_3" -> 3, em ordem crescente (a mesma ordem em que o braço busca)
            const lista = Array.from(selecionadas)
                .map(id => parseInt(id.split("_")[1], 10))
                .sort((a, b) => a - b)
                .join(",");
 
            fetch('/iniciar-retirada?gavetas=' + lista)
                .then(res => {
                    if (res.status === 409) {
                        alert("O braço está ocupado. Aguarde terminar o movimento atual.");
                        return null;
                    }
                    if (!res.ok) throw new Error("HTTP " + res.status);
                    return res.json();
                })
                .then(d => {
                    if (!d) return;
                    if (!d.iniciado) {
                        const msg = MOTIVOS[d.motivo] || "Não foi possível iniciar a retirada.";
                        mostrarStatus(msg);
                        alert(msg);
                        return;
                    }
                    processoAtivo = true;
                    bloquearControles(true);
                    mostrarStatus("Retirada iniciada...");
                    consultarStatusProcesso();
                })
                .catch(err => {
                    console.error("Erro ao iniciar a retirada:", err);
                    alert("Falha de comunicação com o ESP32.");
                });
        });
    }
 
    // ---------- Botão "Parar" ----------
    if (btnParar) {
        btnParar.addEventListener("click", () => {
            if (!processoAtivo) return;
 
            fetch('/parar-processo')
                .then(res => res.json())
                .then(d => {
                    if (d.parando) {
                        mostrarStatus("Parando: o braço termina a peça atual e volta para a HOME...");
                    }
                })
                .catch(err => console.error("Erro ao parar a retirada:", err));
        });
    }
});
