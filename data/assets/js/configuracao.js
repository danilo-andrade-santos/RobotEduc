document.addEventListener("DOMContentLoaded", () => {

    const btnLigar = document.getElementById("ligar");
    const btnDesligar = document.getElementById("desligar");

    const OPACIDADE_ATIVO = "1";
    const OPACIDADE_INATIVO = "0.4";

    let enviando = false;   // evita vários cliques seguidos antes da resposta

    [btnLigar, btnDesligar].forEach(el => {
        if (el) el.style.transition = "opacity 0.3s";
    });

    // true = buzzer ligado | false = desligado | null = sem informação
    function mostrarEstado(ligado) {
        if (btnLigar) btnLigar.style.opacity = ligado === true ? OPACIDADE_ATIVO : OPACIDADE_INATIVO;
        if (btnDesligar) btnDesligar.style.opacity = ligado === false ? OPACIDADE_ATIVO : OPACIDADE_INATIVO;
    }

    // Pergunta ao ESP32 em que estado o buzzer está (sem alterar nada)
    function consultarEstado() {
        if (document.hidden || enviando) return;   // aba em segundo plano: não consulta

        fetch("/status-buzzer")
            .then(res => res.json())
            .then(d => mostrarEstado(d.buzzer === true))
            .catch(() => mostrarEstado(null));
    }

    // Envia o comando e mostra o estado devolvido pelo ESP32
    function enviarComando(rota) {
        if (enviando) return;
        enviando = true;

        fetch(rota)
            .then(res => {
                if (!res.ok) throw new Error("HTTP " + res.status);
                return res.json();
            })
            .then(d => mostrarEstado(d.buzzer === true))
            .catch(err => {
                console.error("Erro ao enviar o comando do buzzer:", err);
                mostrarEstado(null);
                alert("Falha de comunicação com o ESP32.");
            })
            .finally(() => { enviando = false; });
    }

    if (btnLigar) btnLigar.addEventListener("click", () => enviarComando("/buzzer-ligar"));
    if (btnDesligar) btnDesligar.addEventListener("click", () => enviarComando("/buzzer-desligar"));

    mostrarEstado(null);          // até a primeira resposta
    consultarEstado();
    setInterval(consultarEstado, 3000);   // mantém a tela certa se outro aparelho mudar o estado
});
