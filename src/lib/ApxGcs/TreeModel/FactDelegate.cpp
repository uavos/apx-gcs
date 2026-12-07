/*
 * APX Autopilot project <http://docs.uavos.com>
 *
 * Copyright (c) 2003-2020, Aliaksei Stratsilatau <sa@uavos.com>
 * All rights reserved
 *
 * This file is part of APX Ground Control.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */
#include "FactDelegate.h"
#include "FactDelegateArray.h"
#include "FactDelegateMandala.h"
#include "FactDelegateScript.h"
#include "FactTreeModel.h"
#include <QtWidgets>

// Set on an editor when the operator confirmed its value: picked an item of
// the list or pressed Enter. Closing the editor by clicking elsewhere does
// not set it.
static const char *const kConfirmedProperty = "factValueConfirmed";

FactDelegate::FactDelegate(QObject *parent)
    : QItemDelegate(parent)
{
    progressBar = new QProgressBar();
    progressBar->setObjectName("nodeProgressBar");
    progressBar->setMaximum(100);
}
FactDelegate::~FactDelegate()
{
    delete progressBar;
}

QWidget *FactDelegate::createEditor(QWidget *parent,
                                    const QStyleOptionViewItem &option,
                                    const QModelIndex &index) const
{
    QWidget *e = index.data(Fact::EditorWidgetRole).value<QWidget *>();
    if (e) {
        e->setParent(parent);
        e->setContentsMargins(-1, -1, -1, -1);
        return e;
    }

    Fact *f = index.data(Fact::ModelDataRole).value<Fact *>();
    if (!f)
        return QItemDelegate::createEditor(parent, option, index);

    QString units = f->units();
    if (f->enumStrings().size() > 1) {
        QComboBox *cb = new QComboBox(parent);
        cb->setFrame(false);
        cb->addItems(f->enumStrings());
        cb->view()->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
        e = cb;
    } else {
        switch (f->dataType()) {
        default:
            break;
        case Fact::Bool: {
            QComboBox *cb = new QComboBox(parent);
            cb->setFrame(false);
            cb->addItems(QStringList() << QVariant(false).toString() << QVariant(true).toString());
            cb->view()->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
            //cb->view()->setMaximumWidth(cb->view()->sizeHintForColumn(0));
            e = cb;
        } break;
        case Fact::Int: {
            if (units == "s" || units == "min") {
                QLineEdit *le = new QLineEdit(parent);
                le->setFrame(false);
                e = le;
                break;
            }
            if (units == "mandala") {
                QPushButton *btn = createButton(parent);
                connect(btn, &QPushButton::clicked, this, [f, btn]() {
                    new FactDelegateMandala(f, btn);
                });
                return btn;
            }
            QSpinBox *sb = new QSpinBox(parent);
            sb->setMinimum(std::numeric_limits<int>::min());
            sb->setMaximum(std::numeric_limits<int>::max());
            sb->setFrame(false);
            sb->setSingleStep(1);
            if (units == "m")
                sb->setSingleStep(10);
            e = sb;
        } break;
        case Fact::Float: {
            QLineEdit *le = new QLineEdit(parent);
            le->setFrame(false);
            e = le;
            //            QDoubleSpinBox *sb = new QDoubleSpinBox(parent);
            //            sb->setFrame(false);
            //            e = sb;
        } break;
        case Fact::NoFlags: {
            if (f->treeType() == Fact::Group && f->size() > 1
                && f->child(0)->treeType() == Fact::Group && f->value().toString().startsWith('[')
                && f->value().toString().endsWith(']')) {
                QPushButton *btn = createButton(parent);
                connect(btn, &QPushButton::clicked, this, [f, parent]() {
                    new FactDelegateArray(f, parent->parentWidget());
                });
                return btn;
            }
        } break;
        case Fact::Text:
            if (units == "script") {
                QPushButton *btn = createButton(parent);
                connect(btn, &QPushButton::clicked, this, [f, parent]() {
                    new FactDelegateScript(f, parent->parentWidget());
                });
                return btn;
            }
            break;
        }
    }
    if (!e)
        e = QItemDelegate::createEditor(parent, option, index);

    e->setContentsMargins(-1, -1, -1, -1);

    if (auto cb = qobject_cast<QComboBox *>(e)) {
        connect(cb, &QComboBox::activated, cb, [cb]() {
            cb->setProperty(kConfirmedProperty, true);
        });
    }

    //number edits
    if (qobject_cast<QSpinBox *>(e)) {
        QSpinBox *sb = static_cast<QSpinBox *>(e);
        if (!f->min().isNull())
            sb->setMinimum(f->min().toInt());
        if (!f->max().isNull()) {
            long long m = f->max().toLongLong();
            int mi = static_cast<int>(m);
            if (static_cast<long long>(mi) == m)
                sb->setMaximum(mi);
        }
        if (!units.isEmpty()) {
            if (units == "hex") {
                sb->setDisplayIntegerBase(16);
            } else {
                //sb->setSuffix(su.prepend(" "));
            }
        }
    } else if (qobject_cast<QDoubleSpinBox *>(e)) {
        QDoubleSpinBox *sb = static_cast<QDoubleSpinBox *>(e);
        if (!f->min().isNull())
            sb->setMinimum(f->min().toDouble());
        if (!f->max().isNull())
            sb->setMaximum(f->max().toDouble());
        if (!units.isEmpty()) {
            if (units != "lat" && units != "lon") {
                sb->setSuffix(units.prepend(" "));
            }
        }
    }

    return e;
}

QPushButton *FactDelegate::createButton(QWidget *parent) const
{
    QPushButton *btn = new QPushButton(parent);
    //btn->setFlat(true);
    QPalette newPalette = btn->palette();
    newPalette.setBrush(QPalette::Window, QBrush(QColor(255, 255, 255, 80)));
    btn->setPalette(newPalette);
    btn->setBackgroundRole(QPalette::Window);
    btn->setObjectName("treeViewButton");
    return btn;
}
void FactDelegate::setEditorData(QWidget *editor, const QModelIndex &index) const
{
    if (qobject_cast<QPushButton *>(editor))
        return;
    if (editor->hasFocus())
        return;
    QItemDelegate::setEditorData(editor, index);
}
void FactDelegate::setModelData(QWidget *editor,
                                QAbstractItemModel *model,
                                const QModelIndex &index) const
{
    if (qobject_cast<QPushButton *>(editor))
        return;
    Fact *f = index.data(Fact::ModelDataRole).value<Fact *>();
    if (!f->dataType())
        return;

    // The model skips a value equal to the current one, so that closing an
    // editor does not write anything. A value the operator confirmed is
    // written anyway: the unit may have lost it, e.g. after a node reboot,
    // and writing a mandala value sends it again.
    const QByteArray property = editor->metaObject()->userProperty().name();
    if (editor->property(kConfirmedProperty).toBool() && !property.isEmpty()) {
        editor->setProperty(kConfirmedProperty, QVariant());
        const QVariant value = editor->property(property);
        if (index.data(Qt::EditRole).toString() == value.toString()) {
            // the editor holds the text as displayed, rounded to the precision
            // of the fact: the stored value is written, not that text
            f->setValue(f->value());
            return;
        }
    }
    QItemDelegate::setModelData(editor, model, index);
}

bool FactDelegate::eventFilter(QObject *object, QEvent *event)
{
    if (event->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent *>(event)->key();
        if (key == Qt::Key_Enter || key == Qt::Key_Return)
            object->setProperty(kConfirmedProperty, true);
    }
    return QItemDelegate::eventFilter(object, event);
}

void FactDelegate::paint(QPainter *painter,
                         const QStyleOptionViewItem &option,
                         const QModelIndex &index) const
{
    if (index.column() == Fact::FACT_MODEL_COLUMN_DESCR) {
        Fact *f = index.data(Fact::ModelDataRole).value<Fact *>();
        if (f && f->progress() >= 0) {
            //qDebug()<<f<<f->progress();
            if (drawProgress(painter, option, index, f->progress()))
                return;
        }
    }
    QItemDelegate::paint(painter, option, index);
}

bool FactDelegate::drawProgress(QPainter *painter,
                                const QStyleOptionViewItem &option,
                                const QModelIndex &index,
                                int progress) const
{
    if (progress < 0)
        return false;
    QStyleOptionViewItem opt(option);
    int w = opt.rect.width() / 2;
    if (w > 150)
        w = 150;
    else if (w < 80)
        w = 80;
    if (w > opt.rect.width() * 0.9)
        w = opt.rect.width() * 0.9;
    opt.rect.setWidth(opt.rect.width() - w);
    QItemDelegate::paint(painter, opt, index);
    QRect rect(option.rect);
    rect.translate(opt.rect.width(), 0);
    rect.setWidth(w);
    painter->fillRect(rect, index.data(Qt::BackgroundRole).value<QColor>());
    progressBar->resize(rect.size());
    //progressBar->setMaximumHeight(12);
    progressBar->setValue(progress);
    painter->save();
    painter->translate(rect.left(), rect.top() + (rect.height() - progressBar->height()) / 2);
    progressBar->render(painter);
    painter->restore();
    return true;
}

QSize FactDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    return QItemDelegate::sizeHint(option, index);
    /*QSize sz=QItemDelegate::sizeHint(option,index);
  sz.setHeight(QFontMetrics(option.font).height());
  return sz;*/
}
