document.addEventListener("DOMContentLoaded", () => {
 
    const gavetas = document.querySelectorAll("#visualizacao .posicoes-visualizar");
    const campoPecas = document.getElementById("nmr_peca");
    const btnDefinir = document.getElementById("Definir-pecas");
    const btnIniciar = document.getElementById("bnt-iniciar");
    const btnParar = document.getElementById("bnt-parar");
    const statusEl = document.getElementById("status-processo");
 
    let quantidadePecas = null;   // definida pelo botão "Definir peças" (1 a 9)
    let processoAtivo = false;    // true enquanto o ESP32 está guardando peças
    let timerStatus = null;
    let outroProcesso = false;    // true enquanto o ESP32 está retirando peças (página Armário)
 
    // Mensagens para cada motivo de término enviado pelo ESP32
    const MOTIVOS = {
        concluido: "Processo concluído: todas as peças foram armazenadas.",
        parado_pelo_usuario: "Processo parado. O braço voltou para a HOME.",
        armario_cheio: "Armário completamente cheio.",
        sem_peca_coleta: "Não há peça no ponto de coleta (C).",
        pose_peca_indefinida: "A gaveta escolhida não tem POSE_PECA definida no código."
    };
 
    function mostrarStatus(texto) {
        if (statusEl) statusEl.textContent = texto;
    }
 
    // Trava/destrava Definir peças, o campo e Iniciar (Parar fica sempre ativo)
    function bloquearBotoes(bloquear) {
        [btnDefinir, btnIniciar].forEach(el => {
            if (!el) return;
            el.style.opacity = bloquear ? "0.5" : "1";
            el.style.pointerEvents = bloquear ? "none" : "auto";
        });
        if (campoPecas) campoPecas.disabled = bloquear;
    }
 
    // ---------- Cores conforme o RFID ----------
    function atualizarCores() {
        if (document.hidden) return;   // aba em segundo plano: não consulta o ESP32
 
        fetch('/obter-posicoes')
            .then(res => res.json())
            .then(dados => {
                if (!dados) return;
 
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
 
    // ---------- Acompanhamento do processo ----------
    function consultarStatusProcesso() {
        clearTimeout(timerStatus);
 
        fetch('/status-processo')
            .then(res => res.json())
            .then(d => {
                // Retirada de peças (página Armário) ocupando o braço
                if (d.ativo && d.tipo === "retirar") {
                    outroProcesso = true;
                    bloquearBotoes(true);
                    mostrarStatus("Retirando peças (página Armário). Aguarde terminar.");
                    timerStatus = setTimeout(consultarStatusProcesso, 1500);
                    return;
                }
                if (!d.ativo && outroProcesso) {
                    outroProcesso = false;
                    bloquearBotoes(false);
                    mostrarStatus("");
                    return;
                }
 
                if (d.ativo) {
                    processoAtivo = true;
                    bloquearBotoes(true);
                    let texto = d.etapa;
                    if (d.gaveta > 0) texto += " (gaveta " + d.gaveta + ")";
                    texto += " — guardadas " + d.guardadas + " de " + d.pedidas;
                    if (d.parando) texto += ". Parando após a peça atual...";
                    mostrarStatus(texto);
                    timerStatus = setTimeout(consultarStatusProcesso, 1000);
                } else if (processoAtivo) {
                    // acabou de terminar
                    processoAtivo = false;
                    bloquearBotoes(false);
                    quantidadePecas = null;          // precisa definir as peças de novo
                    if (campoPecas) campoPecas.value = "";
 
                    let texto = MOTIVOS[d.motivo] || "Processo finalizado.";
                    if (d.motivo !== "concluido" && d.motivo !== "parado_pelo_usuario") {
                        texto += " Guardadas " + d.guardadas + " de " + d.pedidas + ".";
                        alert(texto);
                    }
                    mostrarStatus(texto);
                }
            })
            .catch(() => {
                if (processoAtivo) timerStatus = setTimeout(consultarStatusProcesso, 2000);
            });
    }
 
    // Se a página for recarregada com o processo em andamento, volta a acompanhar
    consultarStatusProcesso();
 
    // ---------- Definir peças ----------
    if (btnDefinir) {
        btnDefinir.addEventListener("click", () => {
            if (processoAtivo) return;
            const n = parseInt(campoPecas.value, 10);
            if (isNaN(n) || n < 1 || n > 9) {
                alert("Digite um número de peças entre 1 e 9.");
                return;
            }
            quantidadePecas = n;
            mostrarStatus(n + (n === 1 ? " peça definida." : " peças definidas."));
        });
    }
 
    // ---------- Iniciar ----------
    if (btnIniciar) {
        btnIniciar.addEventListener("click", () => {
            if (processoAtivo) return;
            if (quantidadePecas === null) {
                alert("Defina o número de peças antes de iniciar.");
                return;
            }
 
            fetch('/iniciar-processo?pecas=' + quantidadePecas)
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
                        const msg = MOTIVOS[d.motivo] || "Não foi possível iniciar o processo.";
                        mostrarStatus(msg);
                        alert(msg);
                        return;
                    }
                    processoAtivo = true;
                    bloquearBotoes(true);
                    mostrarStatus("Processo iniciado...");
                    consultarStatusProcesso();
                })
                .catch(err => {
                    console.error("Erro ao iniciar o processo:", err);
                    alert("Falha de comunicação com o ESP32.");
                });
        });
    }
 
    // ---------- Parar ----------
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
                .catch(err => console.error("Erro ao parar o processo:", err));
        });
    }
});
