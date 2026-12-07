export type CropProfile = "fresa" | "cebolla" | "ajo";
export type CropStage = "desarrollo" | "cosecha";

export interface AgronomicDiagnosis {
  status:
    | "OPTIMO"
    | "DEFICIT_RIEGO"
    | "EXCESO_RIESGO"
    | "APTO_COSECHA"
    | "DIFERIR_COSECHA";
  badge: string;
  color: "green" | "amber" | "red" | "blue";
  harvestAllowed: boolean;
  prescription: string;
}

export function evaluateAgronomy(
  crop: CropProfile,
  stage: CropStage,
  pct: number
): AgronomicDiagnosis {
  if (crop === "fresa") {
    if (pct < 50) {
      return {
        status: "DEFICIT_RIEGO",
        badge: "Estrés Hídrico Crítico",
        color: "red",
        harvestAllowed: false,
        prescription:
          "Fresa (<50% CC): Raíz somera en déficit severo. Activar riego por goteo inmediato antes de cosechar.",
      };
    }
    if (pct < 70) {
      return {
        status: "DEFICIT_RIEGO",
        badge: "Humedad Sub-Óptima",
        color: "amber",
        harvestAllowed: true,
        prescription:
          "Fresa (50–69% CC): Programar lámina corta de reposición hídrica para conservar firmeza de fruto.",
      };
    }
    if (pct <= 85) {
      return {
        status: "OPTIMO",
        badge: "Óptimo FAO (70–85%)",
        color: "green",
        harvestAllowed: true,
        prescription:
          "Fresa en Capacidad de Campo óptima (70–85%). Calibre y turgencia ideales; recolección habilitada.",
      };
    }
    return {
      status: "EXCESO_RIESGO",
      badge: "Saturación / Riesgo Fúngico",
      color: "blue",
      harvestAllowed: false,
      prescription:
        "Fresa (>85%): Exceso hídrico propicia Botrytis y Phytophthora. Suspender riego y ventilar surco.",
    };
  }

  if (crop === "cebolla") {
    if (stage === "cosecha") {
      if (pct <= 35) {
        return {
          status: "APTO_COSECHA",
          badge: "Apto Cosecha INIA (<=35%)",
          color: "green",
          harvestAllowed: true,
          prescription:
            "Cebolla Roja AQP: Corte de riego cumplido (<=35%). Cuello de bulbo seco y sellado; RECOLECCIÓN APROBADA.",
        };
      }
      return {
        status: "DIFERIR_COSECHA",
        badge: "Riesgo Postcosecha (>35%)",
        color: "red",
        harvestAllowed: false,
        prescription:
          "Cebolla Roja AQP en cosecha con suelo húmedo (>35%): Impide curado del cuello y causa pudrición en almacén. DIFERIR COSECHA.",
      };
    }
    if (pct < 65) {
      return {
        status: "DEFICIT_RIEGO",
        badge: "Déficit en Bulbeo (<65%)",
        color: "red",
        harvestAllowed: false,
        prescription:
          "Cebolla Roja en bulbeo (<65% CC): Déficit reduce calibre comercial. Aplicar riego tecnificado.",
      };
    }
    if (pct <= 80) {
      return {
        status: "OPTIMO",
        badge: "Óptimo Bulbeo (65–80%)",
        color: "green",
        harvestAllowed: true,
        prescription:
          "Cebolla Roja en rango óptimo FAO/INIA de formación de bulbo (65–80% CC).",
      };
    }
    return {
      status: "EXCESO_RIESGO",
      badge: "Exceso Hídrico (>80%)",
      color: "blue",
      harvestAllowed: false,
      prescription:
        "Cebolla Roja (>80%): Riesgo de asfixia radicular y pudrición basal del bulbo.",
    };
  }

  // Ajo (Allium sativum)
  if (stage === "cosecha") {
    if (pct <= 35) {
      return {
        status: "APTO_COSECHA",
        badge: "Extracción Óptima (<=35%)",
        color: "green",
        harvestAllowed: true,
        prescription:
          "Ajo en corte de riego (<=35%): Suelo seco ideal para extracción limpia y curado de cabeza; RECOLECCIÓN APROBADA.",
      };
    }
    return {
      status: "DIFERIR_COSECHA",
      badge: "Suelo Húmedo en Cosecha",
      color: "red",
      harvestAllowed: false,
      prescription:
        "Ajo (>35% en cosecha): Humedad mancha catáfilas y pudre dientes en postcosecha. Esperar secado del surco.",
    };
  }
  if (pct < 75) {
    return {
      status: "DEFICIT_RIEGO",
      badge: "Riesgo Ajo Encañado (<75%)",
      color: "red",
      harvestAllowed: false,
      prescription:
        "Ajo en diferenciación (<75% CC): Estrés hídrico provoca cabezas divididas/encañadas. Regar inmediatamente.",
    };
  }
  if (pct <= 85) {
    return {
      status: "OPTIMO",
      badge: "Óptimo Cabeza (75–85%)",
      color: "green",
      harvestAllowed: true,
      prescription:
        "Ajo en humedad óptima INIA (75–85% CC) para hinchamiento uniforme de dientes.",
    };
  }
  return {
    status: "EXCESO_RIESGO",
    badge: "Saturación (>85%)",
    color: "blue",
    harvestAllowed: false,
    prescription:
      "Ajo (>85%): Exceso de agua favorece pudrición blanca (Sclerotium cepivorum). Drenar.",
  };
}
