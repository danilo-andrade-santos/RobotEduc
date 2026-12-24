/*const meusServos = document.querySelectorAll(".porcentagem_servo");

meusServos.forEach(servo => {

    servo.addEventListener('input', function(){

        const posicaoServo = servo.parentElement.querySelector('.valor_servo');

        posicaoServo.textContent = servo.value;
        
        const idServo = servo.id;
        const angulo = servo.value;

        enviarComandoServo(idServo, angulo);
    });
});

function enviarComandoServo(id, angulo) {
    // Envia a requisição: /set-servo?id=base&value=90
    fetch(`/set-servo?id=${id}&value=${angulo}`)
        .catch(err => console.error('Erro ao enviar:', err));
}*/
document.addEventListener("DOMContentLoaded", () => {
    // Seleção dos elementos do HTML
    // Sliders das POSES: todos os ".porcentagem_servo" EXCETO o slider de calibração
    const meusServos = document.querySelectorAll(".porcentagem_servo:not(#calib_garra)");
    const posicoesArmario = document.querySelectorAll(".armario .posicoes");
    const btnSalvar = document.getElementById("bnt-salvar");
 
    // Posições com leitor RFID (cor verde/vermelha): 9 gavetas + Entrega (10) + Coleta (11)
    const TOTAL_POSICOES_COM_RFID = 11;
 
    let posicaoSelecionada = null; // Armazena a posição ativa (ex: "posicao_1")
    let movendo = false;           // true enquanto o braço está indo até a posição clicada
 
    // Guarda o momento do último salvamento de cada posição
    const ultimoSalvo = {};
 
    // Nomes amigáveis para as posições especiais
    const nomesEspeciais = {
        posicao_10: "Entrega (E)",
        posicao_11: "Coleta (C)"
    };
 
    // Estrutura em memória RAM do navegador (7 eixos)
    let memoriaPosicoes = {
        posicao_1: { base: 90, ombro: 90, cotovelo: 90, pulso_x: 90, pulso_y: 90, garra: 90, Garra: 90, rotacao: 90 },
        posicao_2: { base: 90, ombro: 90, cotovelo: 90, pulso_x: 90, pulso_y: 90, garra: 90, Garra: 90, rotacao: 90 },
        posicao_3: { base: 90, ombro: 90, cotovelo: 90, pulso_x: 90, pulso_y: 90, garra: 90, Garra: 90, rotacao: 90 },
        posicao_4: { base: 90, ombro: 90, cotovelo: 90, pulso_x: 90, pulso_y: 90, garra: 90, Garra: 90, rotacao: 90 },
        posicao_5: { base: 90, ombro: 90, cotovelo: 90, pulso_x: 90, pulso_y: 90, garra: 90, Garra: 90, rotacao: 90 },
        posicao_6: { base: 90, ombro: 90, cotovelo: 90, pulso_x: 90, pulso_y: 90, garra: 90, Garra: 90, rotacao: 90 },
        posicao_7: { base: 90, ombro: 90, cotovelo: 90, pulso_x: 90, pulso_y: 90, garra: 90, Garra: 90, rotacao: 90 },
        posicao_8: { base: 90, ombro: 90, cotovelo: 90, pulso_x: 90, pulso_y: 90, garra: 90, Garra: 90, rotacao: 90 },
        posicao_9: { base: 90, ombro: 90, cotovelo: 90, pulso_x: 90, pulso_y: 90, garra: 90, Garra: 90, rotacao: 90 },
        posicao_10: { base: 90, ombro: 90, cotovelo: 90, pulso_x: 90, pulso_y: 90, garra: 90, Garra: 90, rotacao: 90 },
        posicao_11: { base: 90, ombro: 90, cotovelo: 90, pulso_x: 90, pulso_y: 90, garra: 90, Garra: 90, rotacao: 90 }
    };
 
    // Helper para mapear IDs independentemente de maiúsculas/minúsculas
    function normalizarIdServo(idRaw) {
        const id = idRaw.toLowerCase();
        if (id.includes("base")) return "base";
        if (id.includes("ombro")) return "ombro";
        if (id.includes("cotovelo")) return "cotovelo";
        if (id.includes("pulso_x")) return "pulso_x";
        if (id.includes("pulso_y")) return "pulso_y";
        if (id.includes("garra")) return "garra";
        if (id.includes("rot")) return "rotacao";
        return idRaw;
    }
 
    // 1. Bloqueia os controles no carregamento inicial
    bloquearControles(true);
 
    // 2. Busca inicial das posições
    carregarPosicoesDoESP32();
 
    // 3. Atualização automática das cores (Verde/Vermelho) a cada 3 segundos
    setInterval(() => {
        carregarPosicoesDoESP32();
    }, 3000);
 
    // 4. Seleção de uma posição (gaveta, Entrega ou Coleta)
    posicoesArmario.forEach(posicao => {
        posicao.addEventListener("click", () => {
            if (movendo) return; // espera o braço chegar antes de aceitar outro clique

            posicoesArmario.forEach(p => p.classList.remove("posicao-ativa"));
            posicao.classList.add("posicao-ativa");
 
            posicaoSelecionada = posicao.id;
            atualizarSlidersDaPosicao(posicaoSelecionada);

            // Manda o braço ir até a posição; os controles liberam quando ele chegar
            irParaPosicao(posicaoSelecionada);
        });
    });

    // Envia o braço até a pose salva (o ESP32 move um eixo/grupo por vez)
    function irParaPosicao(idPosicao) {
        movendo = true;
        bloquearControles(true);
        filaServos.clear(); // descarta comandos de slider que ainda não foram enviados

        fetch(`/ir-posicao?id=${idPosicao}`)
            .then(res => {
                if (res.ok) {
                    aguardarFimDoMovimento();
                } else {
                    if (res.status === 409) alert("O braço já está em movimento. Aguarde terminar.");
                    else alert("Não foi possível mover o braço para essa posição.");
                    terminarMovimento();
                }
            })
            .catch(err => {
                console.error("Erro ao enviar o braço para a posição:", err);
                alert("Falha de comunicação com o ESP32.");
                terminarMovimento();
            });
    }

    function aguardarFimDoMovimento() {
        fetch('/status-movimento')
            .then(res => res.json())
            .then(dados => {
                if (dados.movendo) setTimeout(aguardarFimDoMovimento, 300);
                else terminarMovimento();
            })
            .catch(() => setTimeout(aguardarFimDoMovimento, 500));
    }

    function terminarMovimento() {
        movendo = false;
        if (posicaoSelecionada) bloquearControles(false);
    }

    // Depois de salvar: leva o braço de volta para a HOME.
    // A ordem dos eixos na volta (todos menos a base juntos, base por último)
    // é definida no ESP32 (ETAPAS_VOLTA).
    function irParaHome() {
        movendo = true;
        bloquearControles(true);
        filaServos.clear(); // descarta comandos de slider ainda não enviados

        fetch('/ir-home')
            .then(res => {
                if (res.ok) {
                    aguardarFimDoMovimento();
                } else {
                    if (res.status === 409) alert("O braço já está em movimento. Aguarde terminar.");
                    else alert("Não foi possível levar o braço para a HOME.");
                    terminarMovimento();
                }
            })
            .catch(err => {
                console.error("Erro ao enviar o braço para a HOME:", err);
                alert("Falha de comunicação com o ESP32.");
                terminarMovimento();
            });
    }
 
    // Atualiza a posição visual dos sliders ao selecionar uma posição
    function atualizarSlidersDaPosicao(idPosicao) {
        const angulos = memoriaPosicoes[idPosicao];
        if (!angulos) return;
 
        meusServos.forEach(servo => {
            const chave = normalizarIdServo(servo.id);
            const val = angulos[chave] !== undefined ? angulos[chave] : (chave === 'garra' ? (angulos.Garra || angulos.garra) : 90);
 
            servo.value = val;
            const display = servo.closest('.controle-slider')?.querySelector('.valor_servo') || servo.parentElement.querySelector('.valor_servo');
            if (display) display.textContent = val;
        });
    }
 
    // Trava/Destrava sliders e o botão de salvar
    function bloquearControles(bloquear) {
        meusServos.forEach(servo => servo.disabled = bloquear);
 
        if (btnSalvar) {
            if (bloquear) {
                btnSalvar.classList.add("desativado");
            } else {
                btnSalvar.classList.remove("desativado");
            }
        }
    }
 
    // 5. Movimentação dos Sliders em tempo real
    meusServos.forEach(servo => {
        servo.addEventListener('input', function() {
            if (!posicaoSelecionada || movendo) return;
 
            const chave = normalizarIdServo(servo.id);
            const novoValor = parseInt(servo.value, 10);
 
            // Atualiza na RAM do navegador
            memoriaPosicoes[posicaoSelecionada][chave] = novoValor;
            if (chave === "garra") {
                memoriaPosicoes[posicaoSelecionada]["Garra"] = novoValor;
                memoriaPosicoes[posicaoSelecionada]["garra"] = novoValor;
            }
 
            const display = servo.closest('.controle-slider')?.querySelector('.valor_servo') || servo.parentElement.querySelector('.valor_servo');
            if (display) display.textContent = novoValor;
 
            enviarComandoServo(chave, novoValor);
        });
    });

    // ===============================================================
    // LÓGICA PARA OS BOTÕES DE + E - (CLIQUE ÚNICO OU PRESSIONADO CONTÍNUO)
    // ===============================================================
    document.querySelectorAll('.controle-slider').forEach(container => {
        const slider = container.querySelector('input[type="range"]');
        const btnMenos = container.querySelector('.btn-menos');
        const btnMais = container.querySelector('.btn-mais');

        if (!slider || !btnMenos || !btnMais) return;

        const alterarValor = (delta) => {
            // Se for slider das poses e nenhum servo estiver selecionado, não faz nada
            if (slider.classList.contains('porcentagem_servo') && slider.id !== 'calib_garra' && (!posicaoSelecionada || movendo)) {
                return;
            }

            const min = Number(slider.min) || 0;
            const max = Number(slider.max) || 180;
            const step = Number(slider.step) || 1;
            
            let novoValor = Number(slider.value) + (delta * step);
            novoValor = Math.max(min, Math.min(max, novoValor));

            if (novoValor !== Number(slider.value)) {
                slider.value = novoValor;
                // Dispara o evento input nativo para atualizar a UI e acionar o envio para o ESP32
                slider.dispatchEvent(new Event('input', { bubbles: true }));
                slider.dispatchEvent(new Event('change', { bubbles: true }));
            }
        };

        let intervalo = null;
        let timeoutInicial = null;

        const iniciarAjuste = (delta) => {
            alterarValor(delta); // Executa imediatamente no clique único

            timeoutInicial = setTimeout(() => {
                intervalo = setInterval(() => {
                    alterarValor(delta);
                }, 80); // Velocidade de repetição contínua ao segurar
            }, 400); // Tempo de espera antes de começar a repetir
        };

        const pararAjuste = () => {
            clearTimeout(timeoutInicial);
            clearInterval(intervalo);
        };

        // Eventos para Computador (Mouse)
        btnMenos.addEventListener('mousedown', (e) => { e.preventDefault(); iniciarAjuste(-1); });
        btnMais.addEventListener('mousedown', (e) => { e.preventDefault(); iniciarAjuste(1); });

        // Eventos para Celular / Tablet (Touch)
        btnMenos.addEventListener('touchstart', (e) => { e.preventDefault(); iniciarAjuste(-1); });
        btnMais.addEventListener('touchstart', (e) => { e.preventDefault(); iniciarAjuste(1); });

        // Para o ajuste ao soltar
        window.addEventListener('mouseup', pararAjuste);
        window.addEventListener('touchend', pararAjuste);
        window.addEventListener('touchcancel', pararAjuste);
    });
 
    // 6. Salvamento Robusto via HTTP POST
    if (btnSalvar) {
        btnSalvar.addEventListener("click", () => {
            if (!posicaoSelecionada || movendo || btnSalvar.classList.contains("desativado")) return;
            salvarPosicaoNoESP32(posicaoSelecionada);
        });
    }
 
    function salvarPosicaoNoESP32(idPosicao) {
        ultimoSalvo[idPosicao] = Date.now();
 
        meusServos.forEach(servo => {
            const chave = normalizarIdServo(servo.id);
            const val = parseInt(servo.value, 10);
            if (!isNaN(val)) {
                memoriaPosicoes[idPosicao][chave] = val;
                if (chave === "garra") {
                    memoriaPosicoes[idPosicao]["Garra"] = val;
                    memoriaPosicoes[idPosicao]["garra"] = val;
                }
            }
        });
 
        const p = memoriaPosicoes[idPosicao];
        const baseVal = p.base ?? 90;
        const ombroVal = p.ombro ?? 90;
        const cotoveloVal = p.cotovelo ?? 90;
        const pulsoXVal = p.pulso_x ?? 90;
        const pulsoYVal = p.pulso_y ?? 90;
        const garraVal = p.garra ?? (p.Garra ?? 90);
        const rotVal = p.rotacao ?? 90;
 
        const bodyData = new URLSearchParams({
            id: idPosicao,
            base: baseVal,
            ombro: ombroVal,
            cotovelo: cotoveloVal,
            pulso_x: pulsoXVal,
            pulso_y: pulsoYVal,
            garra: garraVal,
            rotacao: rotVal
        });
 
        const h1 = btnSalvar.querySelector("h1");
        const textoOriginal = h1 ? h1.textContent : "Salvar";
        if (h1) h1.textContent = "Salvando...";
 
        fetch('/salvar-posicao', {
            method: 'POST',
            headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
            body: bodyData.toString()
        })
        .then(res => {
            if (res.ok) {
                ultimoSalvo[idPosicao] = Date.now();
                const nome = nomesEspeciais[idPosicao] || idPosicao;
                alert(`Ângulos da ${nome} salvos com sucesso no ESP32!`);
 
                posicaoSelecionada = null;
                posicoesArmario.forEach(p => p.classList.remove("posicao-ativa"));
                bloquearControles(true);

                // Posição salva: o braço volta para a HOME
                irParaHome();
            } else if (res.status === 409) {
                alert("O braço está em operação. Aguarde terminar para salvar.");
            } else {
                alert("Erro ao salvar no ESP32. Tente novamente.");
            }
        })
        .catch(err => {
            console.error("Erro na requisição de salvar:", err);
            alert("Falha de comunicação ao salvar. Tente novamente.");
        })
        .finally(() => {
            if (h1) h1.textContent = textoOriginal;
        });
    }
 
    // 7. CALIBRAÇÃO DA GARRA
    const calibSlider = document.getElementById("calib_garra");
    const calibValor = document.getElementById("calib_valor");
    const btnGarraAberta = document.getElementById("btn-garra-aberta");
    const btnGarraFechada = document.getElementById("btn-garra-fechada");
    const textoAberta = document.getElementById("calib_aberta");
    const textoFechada = document.getElementById("calib_fechada");
 
    if (calibSlider) {
        calibSlider.addEventListener("input", () => {
            const v = parseInt(calibSlider.value, 10);
            if (calibValor) calibValor.textContent = v;
            enviarComandoServo("garra", v);
        });
    }
 
    if (btnGarraAberta) btnGarraAberta.addEventListener("click", () => salvarGarra("aberta"));
    if (btnGarraFechada) btnGarraFechada.addEventListener("click", () => salvarGarra("fechada"));
 
    function salvarGarra(tipo) {
        if (!calibSlider) return;
        const valor = parseInt(calibSlider.value, 10);
        if (isNaN(valor)) return;
 
        const bodyData = new URLSearchParams({ tipo: tipo, valor: valor });
 
        fetch('/salvar-garra', {
            method: 'POST',
            headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
            body: bodyData.toString()
        })
        .then(res => {
            if (res.ok) {
                if (tipo === "aberta" && textoAberta) textoAberta.textContent = valor;
                if (tipo === "fechada" && textoFechada) textoFechada.textContent = valor;
            } else if (res.status === 409) {
                alert("O braço está em operação. Aguarde terminar para salvar.");
            } else if (res.status === 400) {
                alert("Valor recusado: aberta e fechada precisam ser diferentes.");
            } else {
                alert("Erro ao salvar a garra no ESP32. Tente novamente.");
            }
        })
        .catch(err => {
            console.error("Erro ao salvar a garra:", err);
            alert("Falha de comunicação ao salvar a garra. Tente novamente.");
        });
    }
 
    function carregarGarraDoESP32(tentativa = 1) {
        fetch('/obter-garra')
            .then(res => res.json())
            .then(dados => {
                if (!dados) return;
                if (textoAberta) textoAberta.textContent = dados.aberta;
                if (textoFechada) textoFechada.textContent = dados.fechada;
                if (calibSlider && dados.atual !== undefined) {
                    calibSlider.value = dados.atual;
                    if (calibValor) calibValor.textContent = dados.atual;
                }
            })
            .catch(err => {
                if (tentativa < 3) {
                    setTimeout(() => carregarGarraDoESP32(tentativa + 1), 2000);
                } else {
                    console.log("Erro ao obter a calibração da garra:", err);
                }
            });
    }
 
    carregarGarraDoESP32();
 
    function carregarPosicoesDoESP32() {
        const inicioDoPedido = Date.now();
 
        fetch('/obter-posicoes')
            .then(res => res.json())
            .then(dadosDoESP => {
                if (!dadosDoESP) return;
 
                Object.keys(dadosDoESP).forEach(key => {
                    if (key === posicaoSelecionada) return;
                    if (ultimoSalvo[key] && ultimoSalvo[key] >= inicioDoPedido) return;
 
                    memoriaPosicoes[key] = { ...memoriaPosicoes[key], ...dadosDoESP[key] };
                });
 
                atualizarCoresArmario(dadosDoESP);
            })
            .catch(err => console.log("Erro ao obter dados do ESP32:", err));
    }
 
    function atualizarCoresArmario(dados) {
        for (let i = 1; i <= TOTAL_POSICOES_COM_RFID; i++) {
            const idPosicao = `posicao_${i}`;
            const elementoPosicao = document.getElementById(idPosicao);
 
            if (elementoPosicao && dados[idPosicao]) {
                elementoPosicao.classList.remove("livre", "ocupada");
 
                if (dados[idPosicao].ocupado === true) {
                    elementoPosicao.classList.add("ocupada");
                } else {
                    elementoPosicao.classList.add("livre");
                }
            }
        }
    }
 
    const filaServos = new Map();
    let isSending = false;
 
    function enviarComandoServo(id, angulo) {
        filaServos.set(id, angulo);
        if (!isSending) processarFilaServo();
    }
 
    function processarFilaServo() {
        if (filaServos.size === 0) {
            isSending = false;
            return;
        }
 
        isSending = true;
        const [id, angulo] = filaServos.entries().next().value;
        filaServos.delete(id);
 
        let falhou = false;
        fetch(`/set-servo?id=${id}&value=${angulo}`)
            .then(res => {
                if (res.status === 409) {
                    filaServos.clear();
                    console.warn("Braço ocupado: comando de servo ignorado.");
                    return;
                }
                if (!res.ok) throw new Error("HTTP " + res.status);
            })
            .catch(err => {
                falhou = true;
                console.error('Erro ao enviar para o ESP32:', err);
                if (!filaServos.has(id)) filaServos.set(id, angulo);
            })
            .finally(() => {
                setTimeout(processarFilaServo, falhou ? 200 : 35);
            });
    }
});