/*
 * pathcombobox.c
 *
 * Copyright 2013-2021 AmatCoder
 *
 * This file is part of Mednaffe.
 *
 * Mednaffe is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * Mednaffe is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Mednaffe; if not, see <http://www.gnu.org/licenses/>.
 *
 *
 */


#include "pathcombobox.h"
#include "widgets/dialogs.h"


typedef struct _PathComboBoxClass PathComboBoxClass;

struct _PathComboBoxClass {
  GtkBoxClass parent_class;
};


enum  {
  PATH_COMBO_BOX_SELECTED_SIGNAL,
  PATH_COMBO_BOX_NUM_SIGNALS
};

static guint path_combo_box_signals[PATH_COMBO_BOX_NUM_SIGNALS] = {0};


G_DEFINE_TYPE (PathComboBox, path_combo_box, GTK_TYPE_BOX);


static void
path_combo_box_add_to_combo (PathComboBox* self,
                             const gchar* item)
{
  GtkTreeIter iter;

  g_return_if_fail (self != NULL);
  g_return_if_fail (item != NULL);

  GtkTreeStore* store = (GtkTreeStore*) gtk_combo_box_get_model (self->combo);

  gtk_tree_store_append (store, &iter, NULL);
  gtk_tree_store_set (store, &iter, 0, item,
                                    1, FALSE,
                                    2, FALSE,
                                    3, "*.*",
                                    4, "",
                                    5, "",
                                    6, 0,
                                    7, 0,
                                    -1);

  gtk_combo_box_set_active_iter (self->combo, &iter);
}


static void
path_combo_box_add_clicked (GtkButton* sender,
                            gpointer self)
{
  g_return_if_fail (self != NULL);

  GtkWidget* toplevel = gtk_widget_get_toplevel ((GtkWidget*) self);
  gchar* filename = select_path (toplevel, TRUE);

  if (filename)
  {
    path_combo_box_add_to_combo (self, filename);
    g_free (filename);
  }
}


static void
path_combo_box_changed (GtkComboBox* sender,
                        gpointer self)
{
  g_return_if_fail (self != NULL);

  GtkTreeIter iter;
  gboolean valid;
  PathComboBox* pcb = self;

  valid = gtk_combo_box_get_active_iter (pcb->combo, &iter);

  if (valid)
    g_signal_emit (pcb, path_combo_box_signals[PATH_COMBO_BOX_SELECTED_SIGNAL], 0, &iter);
  else
    g_signal_emit (pcb, path_combo_box_signals[PATH_COMBO_BOX_SELECTED_SIGNAL], 0, NULL);
}


void
path_combo_box_move_to_item (PathComboBox* self, gboolean down)
{
  g_return_if_fail (self != NULL);

  GtkTreeIter iter;
  GtkTreeModel* store = gtk_combo_box_get_model (self->combo);

  if (!gtk_combo_box_get_active_iter (self->combo, &iter))
    return;

  if ((down) && (gtk_tree_model_iter_next (store, &iter)))
    gtk_combo_box_set_active_iter (self->combo, &iter);

  if ((!down) && (gtk_tree_model_iter_previous (store, &iter)))
    gtk_combo_box_set_active_iter (self->combo, &iter);
}


void
path_combo_box_save_panel_position (PathComboBox* self,
                                    gint vpos,
                                    gint hpos)
{
  g_return_if_fail (self != NULL);

  GtkTreeIter iter;
  gboolean valid = gtk_combo_box_get_active_iter (self->combo, &iter);

  if (valid)
  {
    GtkTreeStore* store = (GtkTreeStore*) gtk_combo_box_get_model (self->combo);
    gtk_tree_store_set (store, &iter, 6, vpos, 7, hpos, -1);
  }
}


static gchar*
path_combo_box_escape (const gchar* value)
{
  GString* out = g_string_new (NULL);
  const gchar* p;

  for (p = value; *p != '\0'; p++)
  {
    if ((*p == '\\') || (*p == ','))
      g_string_append_c (out, '\\');

    g_string_append_c (out, *p);
  }

  return g_string_free (out, FALSE);
}


static gchar**
path_combo_box_split (const gchar* value)
{
  GPtrArray* fields = g_ptr_array_new ();
  GString* field = g_string_new (NULL);
  const gchar* p;

  for (p = value; ; p++)
  {
    if ((*p == '\\') && (p[1] != '\0'))
    {
      p++;
      g_string_append_c (field, *p);
    }
    else if ((*p == ',') || (*p == '\0'))
    {
      g_ptr_array_add (fields, g_strdup (field->str));
      g_string_truncate (field, 0);

      if (*p == '\0')
        break;
    }
    else
      g_string_append_c (field, *p);
  }

  g_string_free (field, TRUE);
  g_ptr_array_add (fields, NULL);

  return (gchar**) g_ptr_array_free (fields, FALSE);
}


gchar**
path_combo_box_get_dirs (PathComboBox* self,
                         gsize* length)
{
  g_return_val_if_fail (self != NULL, NULL);
  g_return_val_if_fail (length != NULL, NULL);

  GtkTreeIter iter;
  GPtrArray* rows = g_ptr_array_new_with_free_func (g_free);

  GtkTreeModel* store = gtk_combo_box_get_model (self->combo);
  gboolean next = gtk_tree_model_get_iter_first ((GtkTreeModel*) store, &iter);

  while (next)
  {
    gboolean scan;
    gboolean hide;
    gchar* path;
    gchar* filters;
    gchar* sa;
    gchar* sb;
    gint ppv;
    gint pph;

    gtk_tree_model_get ((GtkTreeModel*) store, &iter, 0, &path,
                                                      1, &scan,
                                                      2, &hide,
                                                      3, &filters,
                                                      4, &sa,
                                                      5, &sb,
                                                      6, &ppv,
                                                      7, &pph,
                                                      -1);

    gchar* ppv_str = g_strdup_printf ("%i", ppv);
    gchar* pph_str = g_strdup_printf ("%i", pph);
    gchar* epath = path_combo_box_escape (path);
    gchar* efilters = path_combo_box_escape (filters);
    gchar* esa = path_combo_box_escape (sa);
    gchar* esb = path_combo_box_escape (sb);

    gchar* row = g_strdup_printf ("%s,%s,%s,%s,%s,%s,%s,%s", epath,
                                  scan ? "true" : "false",
                                  hide ? "true" : "false",
                                  efilters,
                                  esa,
                                  esb,
                                  ppv_str,
                                  pph_str);

    g_ptr_array_add (rows, row);

    g_free (esb);
    g_free (esa);
    g_free (efilters);
    g_free (epath);
    g_free (pph_str);
    g_free (ppv_str);
    g_free (sb);
    g_free (sa);
    g_free (filters);
    g_free (path);

    next = gtk_tree_model_iter_next ((GtkTreeModel*) store, &iter);
  }

  *length = rows->len;
  g_ptr_array_add (rows, NULL);

  return (gchar**) g_ptr_array_free (rows, FALSE);
}


void
path_combo_box_set_dirs (PathComboBox* self,
                         gchar** st,
                         gsize length,
                         gboolean escaped)
{
  g_return_if_fail (self != NULL);

  if (length == 0)
    return;

  g_return_if_fail (st != NULL);

  guint i = 0;

  while (length > i)
  {
    GtkTreeIter iter;
    gchar** values;
    gchar* path_value;
    gsize n;
    gsize offset = 0;
    gint a;
    gint b;

    if (st[i] == NULL)
    {
      i++;
      continue;
    }

    if (escaped)
      values = path_combo_box_split (st[i]);
    else
      values = g_strsplit (st[i], ",", -1);

    n = g_strv_length (values);

    if ((n < 8) || (values[0][0] == '\0'))
    {
      g_strfreev (values);
      i++;
      continue;
    }

    /* Accept old entries where commas in a path were not escaped. */
    if (n > 8)
    {
      GString* joined = g_string_new (values[0]);

      for (gsize k = 1; k <= (n - 8); k++)
      {
        g_string_append_c (joined, ',');
        g_string_append (joined, values[k]);
      }

      path_value = g_string_free (joined, FALSE);
      offset = n - 8;
    }
    else
      path_value = g_strdup (values[0]);

    a = g_ascii_strtoll (values[offset + 6], NULL, 0);
    b = g_ascii_strtoll (values[offset + 7], NULL, 0);

    GtkTreeStore* store = (GtkTreeStore*) gtk_combo_box_get_model (self->combo);
    gtk_tree_store_append (store, &iter, NULL);

    gtk_tree_store_set (store, &iter, 0, path_value,
                                      1, (g_strcmp0 (values[offset + 1], "true") == 0),
                                      2, (g_strcmp0 (values[offset + 2], "true") == 0),
                                      3, values[offset + 3],
                                      4, values[offset + 4],
                                      5, values[offset + 5],
                                      6, a,
                                      7, b,
                                      -1);

    g_free (path_value);
    g_strfreev (values);
    i++;
  }
}


PathComboBox*
path_combo_box_new (void)
{
  GtkCellRendererText* renderer;
  GtkButton* button;

  PathComboBox *self = (PathComboBox*) g_object_new (path_combo_box_get_type (), NULL);

  GtkTreeStore* store = gtk_tree_store_new (8, G_TYPE_STRING,
                                            G_TYPE_BOOLEAN,
                                            G_TYPE_BOOLEAN,
                                            G_TYPE_STRING,
                                            G_TYPE_STRING,
                                            G_TYPE_STRING,
                                            G_TYPE_INT,
                                            G_TYPE_INT,
                                            -1);

  self->combo = (GtkComboBox*) gtk_combo_box_new_with_model ((GtkTreeModel*) store);
  g_object_unref (store);

  GtkBindingSet *binding_set = gtk_binding_set_by_class (G_OBJECT_GET_CLASS (self->combo));
  gtk_binding_entry_remove (binding_set, GDK_KEY_Down, 0);
  gtk_binding_entry_remove (binding_set, GDK_KEY_Up, 0);

  renderer = (GtkCellRendererText*) gtk_cell_renderer_text_new ();

  gtk_cell_layout_pack_start ((GtkCellLayout*) self->combo, (GtkCellRenderer*) renderer, TRUE);
  gtk_cell_layout_add_attribute ((GtkCellLayout*) self->combo, (GtkCellRenderer*) renderer, "text", 0);

  button = (GtkButton*) gtk_button_new_from_icon_name ("list-add", (GtkIconSize) GTK_ICON_SIZE_BUTTON);
  gtk_button_set_label (button, "Add Folder");

  gtk_box_pack_start ((GtkBox*) self, (GtkWidget*) self->combo, TRUE, TRUE, 0);
  gtk_box_pack_end ((GtkBox*) self, (GtkWidget*) button, FALSE, TRUE, 0);
  gtk_box_set_spacing ((GtkBox*) self, 16);

  g_signal_connect_object (button, "clicked", (GCallback) path_combo_box_add_clicked, self, 0);
  g_signal_connect_object (self->combo, "changed", (GCallback) path_combo_box_changed, self, 0);

  gtk_widget_show_all ((GtkWidget*) self);

  return self;
}


static void
path_combo_box_init (PathComboBox * self)
{
}


static void
path_combo_box_class_init (PathComboBoxClass * klass)
{
  path_combo_box_signals[PATH_COMBO_BOX_SELECTED_SIGNAL] = g_signal_new ("selected",
                                                                          path_combo_box_get_type (),
                                                                          G_SIGNAL_RUN_LAST,
                                                                          0,
                                                                          NULL,
                                                                          NULL,
                                                                          g_cclosure_marshal_VOID__POINTER,
                                                                          G_TYPE_NONE,
                                                                          1,
                                                                          G_TYPE_POINTER);
}
