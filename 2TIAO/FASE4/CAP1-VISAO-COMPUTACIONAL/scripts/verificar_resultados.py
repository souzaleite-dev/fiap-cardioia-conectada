#!/usr/bin/env python3
"""Reproduz a avaliação das duas redes salvas sem retreinar os modelos."""
import argparse
import hashlib
import json
import tempfile
import urllib.request
from pathlib import Path

import numpy as np
import torch
from PIL import Image
from sklearn.metrics import accuracy_score, confusion_matrix, precision_recall_fscore_support
from torch import nn
from torch.utils.data import DataLoader, Dataset
from torchvision import models, transforms

ROOT = Path(__file__).resolve().parents[1]
DATA_URL = 'https://zenodo.org/records/10519652/files/pneumoniamnist.npz?download=1'
DATA_MD5 = '28209eda62fecd6e6a2d98b1501bb15f'
BASE_SHA256 = 'f37072fd47e89c5e827621c5baffa7500819f7896bbacec160b1a16c560e07ec'


class CNNBasica(nn.Module):
    def __init__(self):
        super().__init__()
        self.camadas = nn.Sequential(
            nn.Conv2d(3, 16, 3, padding=1), nn.ReLU(), nn.MaxPool2d(2),
            nn.Conv2d(16, 32, 3, padding=1), nn.ReLU(), nn.MaxPool2d(2),
            nn.Conv2d(32, 64, 3, padding=1), nn.ReLU(), nn.AdaptiveAvgPool2d(1),
            nn.Flatten(), nn.Linear(64, 2),
        )

    def forward(self, x):
        return self.camadas(x)


PREPARO = transforms.Compose([
    transforms.Resize((64, 64), interpolation=transforms.InterpolationMode.BILINEAR),
    transforms.Grayscale(num_output_channels=3), transforms.ToTensor(),
    transforms.Normalize(mean=[0.485, 0.456, 0.406], std=[0.229, 0.224, 0.225]),
])


class RaiosX(Dataset):
    def __init__(self, images, labels):
        self.images, self.labels = images, labels

    def __len__(self):
        return len(self.labels)

    def __getitem__(self, index):
        return PREPARO(Image.fromarray(self.images[index], mode='L')), int(self.labels[index])


def md5(path):
    return hashlib.md5(path.read_bytes()).hexdigest()


def evaluate(model, loader):
    model.eval()
    truth, predictions = [], []
    with torch.inference_mode():
        for x, y in loader:
            predictions.extend(model(x).argmax(1).tolist())
            truth.extend(y.tolist())
    precision, recall, f1, _ = precision_recall_fscore_support(
        truth, predictions, average='binary', pos_label=1, zero_division=0,
    )
    return {
        'accuracy': float(accuracy_score(truth, predictions)),
        'precision': float(precision), 'recall': float(recall), 'f1': float(f1),
        'confusion_matrix': confusion_matrix(truth, predictions, labels=[0, 1]).tolist(),
    }


def run(data_path, weights_path):
    if md5(data_path) != DATA_MD5:
        raise ValueError('Checksum do PneumoniaMNIST não confere; avaliação interrompida.')
    with np.load(data_path, allow_pickle=False) as data:
        images, labels = data['test_images'].copy(), data['test_labels'].reshape(-1).copy()
    if len(labels) != 624:
        raise ValueError('O conjunto de teste deveria conter 624 imagens.')
    loader = DataLoader(RaiosX(images, labels), batch_size=64, shuffle=False, num_workers=0)
    torch.set_num_threads(4)
    cnn = CNNBasica()
    cnn.load_state_dict(torch.load(ROOT / 'modelos/cnn_basica.pt', map_location='cpu', weights_only=True))
    resnet = models.resnet18(weights=None)
    if weights_path:
        if hashlib.sha256(weights_path.read_bytes()).hexdigest() != BASE_SHA256:
            raise ValueError('SHA-256 dos pesos oficiais ResNet18 não confere.')
        state = torch.load(weights_path, map_location='cpu', weights_only=True)
    else:
        # Torchvision baixa os pesos oficiais se ainda não estiverem no cache.
        state = models.ResNet18_Weights.IMAGENET1K_V1.get_state_dict(progress=True, check_hash=True)
    resnet.load_state_dict(state)
    resnet.fc = nn.Linear(512, 2)
    resnet.fc.load_state_dict(torch.load(ROOT / 'modelos/resnet18_cabeca.pt', map_location='cpu', weights_only=True))
    got = {'cnn_zero': evaluate(cnn, loader), 'resnet18_cabeca': evaluate(resnet, loader)}
    expected = json.loads((ROOT / 'resultados.json').read_text(encoding='utf-8'))
    for name, metrics in got.items():
        if metrics['confusion_matrix'] != expected[name]['confusion_matrix']:
            raise AssertionError(f'Matriz de {name} diverge do registro: {metrics["confusion_matrix"]}')
        for key in ('accuracy', 'precision', 'recall', 'f1'):
            if abs(metrics[key] - expected[name][key]) > 1e-10:
                raise AssertionError(f'Métrica {name}/{key} diverge do registro.')
    print(json.dumps(got, ensure_ascii=False, indent=2))
    print('\nOK: matrizes e métricas reproduzidas com os pesos da entrega.')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--dados', type=Path, help='NPZ já baixado; caso ausente baixa em pasta temporária')
    parser.add_argument('--resnet-pesos', type=Path, help='Pesos oficiais locais; caso ausente usa cache/ download torchvision')
    args = parser.parse_args()
    if args.dados:
        run(args.dados, args.resnet_pesos)
    else:
        with tempfile.TemporaryDirectory(prefix='cardioia-dados-') as directory:
            target = Path(directory) / 'pneumoniamnist.npz'
            print('Baixando PneumoniaMNIST oficial para pasta temporária...')
            urllib.request.urlretrieve(DATA_URL, target)
            run(target, args.resnet_pesos)


if __name__ == '__main__':
    main()
