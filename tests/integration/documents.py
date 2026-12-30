# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Perspicio OS
"""Um documento pequeno de cada formato, com uma palavra própria em cada um."""
import os
import sys
import zipfile
d = sys.argv[1]
os.makedirs(d, exist_ok=True)
def w(n, b): open(os.path.join(d, n), 'wb').write(b if isinstance(b, bytes) else b.encode())
def z(n, files):
    with zipfile.ZipFile(os.path.join(d, n), 'w', zipfile.ZIP_DEFLATED) as f:
        for k, v in files.items(): f.writestr(k, v)
def phrase(p): return f'Ata da reunião. O planejamento estratégico de {p} foi aprovado pela diretoria.'
w('nota.txt', 'cabeçalho\n' * 50 + phrase('textoplano') + '\nfim\n')
w('nota.md', '# Título\n\n' + phrase('markdownzz') + '\n')
w('nota.csv', 'item;valor\n' + phrase('csvzz') + ';10\n')
w('programa.py', '# ' + phrase('pythonzz') + '\nprint(1)\n')
w('programa.cpp', '// ' + phrase('cppzz') + '\nint main(){}\n')
CT = '<?xml version="1.0"?><Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types"><Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/><Default Extension="xml" ContentType="application/xml"/><Override PartName="/%s" ContentType="%s"/></Types>'
RL = '<?xml version="1.0"?><Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships"><Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" Target="%s"/></Relationships>'
o = 'application/vnd.openxmlformats-officedocument.'
z('carta.docx', {'[Content_Types].xml': CT % ('word/document.xml', o+'wordprocessingml.document.main+xml'), '_rels/.rels': RL % 'word/document.xml',
  'word/document.xml': '<?xml version="1.0"?><w:document xmlns:w="http://schemas.openxmlformats.org/wordprocessingml/2006/main"><w:body><w:p><w:r><w:t>%s</w:t></w:r></w:p></w:body></w:document>' % phrase('docxzz')})
z('tabela.xlsx', {'[Content_Types].xml': CT % ('xl/workbook.xml', o+'spreadsheetml.sheet.main+xml'), '_rels/.rels': RL % 'xl/workbook.xml',
  'xl/workbook.xml': '<workbook xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"/>',
  'xl/sharedStrings.xml': '<?xml version="1.0"?><sst xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"><si><t>%s</t></si></sst>' % phrase('xlsxzz'),
  'xl/worksheets/sheet1.xml': '<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"><sheetData><row><c t="s"><v>0</v></c></row></sheetData></worksheet>'})
z('aula.pptx', {'[Content_Types].xml': CT % ('ppt/presentation.xml', o+'presentationml.presentation.main+xml'), '_rels/.rels': RL % 'ppt/presentation.xml',
  'ppt/presentation.xml': '<p:presentation xmlns:p="http://schemas.openxmlformats.org/presentationml/2006/main"/>',
  'ppt/slides/slide1.xml': '<?xml version="1.0"?><p:sld xmlns:p="http://schemas.openxmlformats.org/presentationml/2006/main" xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main"><p:cSld><p:spTree><p:sp><p:txBody><a:p><a:r><a:t>%s</a:t></a:r></a:p></p:txBody></p:sp></p:spTree></p:cSld></p:sld>' % phrase('pptxzz')})
for n, k, inner in (('carta.odt', 'text', '<office:text><text:p>%s</text:p></office:text>' % phrase('odtzz')),
                    ('tabela.ods', 'spreadsheet', '<office:spreadsheet><table:table><table:table-row><table:table-cell><text:p>%s</text:p></table:table-cell></table:table-row></table:table></office:spreadsheet>' % phrase('odszz')),
                    ('aula.odp', 'presentation', '<office:presentation><draw:page><draw:frame><draw:text-box><text:p>%s</text:p></draw:text-box></draw:frame></draw:page></office:presentation>' % phrase('odpzz'))):
    ns = ' '.join(f'xmlns:{a}="urn:oasis:names:tc:opendocument:xmlns:{b}:1.0"' for a, b in (('office','office'),('text','text'),('table','table'),('draw','drawing'),('manifest','manifest')))
    z(n, {'mimetype': 'application/vnd.oasis.opendocument.' + k, 'content.xml': f'<?xml version="1.0"?><office:document-content {ns}><office:body>{inner}</office:body></office:document-content>',
          'meta.xml': f'<?xml version="1.0"?><office:document-meta {ns}><office:meta/></office:document-meta>',
          'META-INF/manifest.xml': f'<?xml version="1.0"?><manifest:manifest {ns}/>'})
def pdf(pages):
    objs = ['<< /Type /Catalog /Pages 2 0 R >>', None, '<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>']
    kids = []
    for t in pages:
        s = b'BT /F1 12 Tf 50 700 Td (' + t.encode('cp1252').replace(b'(', b'\\(').replace(b')', b'\\)') + b') Tj ET'
        objs.append((b'<< /Length %d >>\nstream\n' % len(s)) + s + b'\nendstream'); c = len(objs)
        objs.append(f'<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /Contents {c} 0 R /Resources << /Font << /F1 3 0 R >> >> >>'); kids.append(len(objs))
    objs[1] = f'<< /Type /Pages /Kids [{" ".join(f"{k} 0 R" for k in kids)}] /Count {len(kids)} >>'
    out = b'%PDF-1.4\n'; pos = []
    for i, ob in enumerate(objs, 1):
        pos.append(len(out)); out += b'%d 0 obj\n' % i + (ob if isinstance(ob, bytes) else ob.encode()) + b'\nendobj\n'
    x = len(out); out += b'xref\n0 %d\n0000000000 65535 f \n' % (len(objs)+1) + b''.join(b'%010d 00000 n \n' % p for p in pos)
    return out + b'trailer << /Size %d /Root 1 0 R >>\nstartxref\n%d\n%%%%EOF\n' % (len(objs)+1, x)
w('manual.pdf', pdf(['Capa', 'Sumario', phrase('pdfzz')]))
w('quebrado.pdf', b'%PDF-1.4\nisto nao e um pdf'); w('quebrado.docx', b'PK\x03\x04lixo')
