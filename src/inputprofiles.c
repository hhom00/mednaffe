/*
 * inputprofiles.c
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


#include "inputprofiles.h"
#include "widgets/medcombobox.h"
#include "widgets/medentry.h"
#include "widgets/medinput.h"

#include <gio/gio.h>
#include <string.h>


#define N_PROFILES 3
#define PROFILES_GROUP "InputProfiles"
#define PROFILE_GROUP_PREFIX "InputProfile "


typedef struct {
  gchar* port_id;
  gint selected;
  GHashTable* overrides[N_PROFILES];
} PortState;


typedef struct {
  MedWidget* widget;
  gchar* command;
  gulong realize_handler;
} PortWidget;


typedef struct {
  InputProfiles* self;
  PortState* state;
  GtkComboBoxText* combo;
  gulong combo_handler;
  GPtrArray* widgets;
} PortBinding;


typedef struct {
  GtkWidget* page;
  GPtrArray* widgets;
} PageGroup;


struct _InputProfiles {
  GHashTable* table;
  GHashTable* states;
  GPtrArray* bindings;
  GHashTable* widget_to_binding;
  GHashTable* command_is_string;
  GHashTable* base_snapshot;
  gboolean suspended;
  gboolean updating;
};


static void
port_state_free (gpointer data)
{
  PortState* st = data;
  gint i;

  if (st == NULL)
    return;

  g_free (st->port_id);

  for (i = 0; i < N_PROFILES; i++)
  {
    if (st->overrides[i] != NULL)
      g_hash_table_destroy (st->overrides[i]);
  }

  g_free (st);
}


static PortState*
input_profiles_get_state (InputProfiles* self,
                          const gchar* port_id,
                          gboolean create)
{
  PortState* st = g_hash_table_lookup (self->states, port_id);

  if ((st == NULL) && create)
  {
    gint i;

    st = g_new0 (PortState, 1);
    st->port_id = g_strdup (port_id);
    st->selected = 0;

    for (i = 0; i < N_PROFILES; i++)
      st->overrides[i] = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_free);

    g_hash_table_insert (self->states, g_strdup (port_id), st);
  }

  return st;
}


static void
port_binding_free (PortBinding* b,
                   gboolean disconnect)
{
  guint i;

  if (b == NULL)
    return;

  if (disconnect && (b->combo != NULL) && (b->combo_handler != 0) &&
      g_signal_handler_is_connected (b->combo, b->combo_handler))
    g_signal_handler_disconnect (b->combo, b->combo_handler);

  if (b->widgets != NULL)
  {
    for (i = 0; i < b->widgets->len; i++)
    {
      PortWidget* pw = g_ptr_array_index (b->widgets, i);

      if (disconnect && (pw->realize_handler != 0) &&
          g_signal_handler_is_connected (pw->widget, pw->realize_handler))
        g_signal_handler_disconnect (pw->widget, pw->realize_handler);

      g_free (pw->command);
      g_free (pw);
    }

    g_ptr_array_free (b->widgets, TRUE);
  }

  g_free (b);
}


static void
page_group_free (gpointer data)
{
  PageGroup* g = data;

  if (g == NULL)
    return;

  if (g->widgets != NULL)
    g_ptr_array_free (g->widgets, TRUE);

  g_free (g);
}


typedef struct {
  InputProfiles* self;
  gboolean in_string_object;
  gboolean capture_command;
  GString* command;
} StringCommandScan;


static void
input_profiles_scan_start (GMarkupParseContext* context,
                           const gchar* element_name,
                           const gchar** attribute_names,
                           const gchar** attribute_values,
                           gpointer user_data,
                           GError** error)
{
  StringCommandScan* scan = user_data;
  const gchar* class_name = NULL;
  const gchar* prop_name = NULL;
  gint i;

  (void) context;
  (void) error;

  if (g_strcmp0 (element_name, "object") == 0)
  {
    for (i = 0; attribute_names[i] != NULL; i++)
    {
      if (g_strcmp0 (attribute_names[i], "class") == 0)
        class_name = attribute_values[i];
    }

    if ((g_strcmp0 (class_name, "MedInput") == 0) ||
        (g_strcmp0 (class_name, "MedEntry") == 0))
    {
      scan->in_string_object = TRUE;
      scan->capture_command = FALSE;
    }
  }
  else if ((g_strcmp0 (element_name, "property") == 0) && scan->in_string_object)
  {
    for (i = 0; attribute_names[i] != NULL; i++)
    {
      if (g_strcmp0 (attribute_names[i], "name") == 0)
        prop_name = attribute_values[i];
    }

    if (g_strcmp0 (prop_name, "command") == 0)
    {
      scan->capture_command = TRUE;
      g_string_truncate (scan->command, 0);
    }
  }
}


static void
input_profiles_scan_text (GMarkupParseContext* context,
                          const gchar* text,
                          gsize text_len,
                          gpointer user_data,
                          GError** error)
{
  StringCommandScan* scan = user_data;

  (void) context;
  (void) error;

  if (scan->capture_command)
    g_string_append_len (scan->command, text, text_len);
}


static void
input_profiles_scan_end (GMarkupParseContext* context,
                         const gchar* element_name,
                         gpointer user_data,
                         GError** error)
{
  StringCommandScan* scan = user_data;

  (void) context;
  (void) error;

  if (g_strcmp0 (element_name, "property") == 0)
  {
    if (scan->capture_command)
    {
      gchar* command = g_strstrip (g_strdup (scan->command->str));

      if (command[0] != '\0')
        g_hash_table_add (scan->self->command_is_string, command);
      else
        g_free (command);

      scan->capture_command = FALSE;
    }
  }
  else if (g_strcmp0 (element_name, "object") == 0)
  {
    scan->in_string_object = FALSE;
    scan->capture_command = FALSE;
  }
}


static void
input_profiles_scan_string_commands (InputProfiles* self)
{
  static const GMarkupParser parser = {
    input_profiles_scan_start,
    input_profiles_scan_end,
    input_profiles_scan_text,
    NULL,
    NULL
  };
  gchar** names;
  gint i;

  names = g_resources_enumerate_children ("/com/github/mednaffe",
                                          G_RESOURCE_LOOKUP_FLAGS_NONE,
                                          NULL);

  if (names == NULL)
    return;

  for (i = 0; names[i] != NULL; i++)
  {
    gchar* path;
    GBytes* bytes;
    gsize size;
    const gchar* data;
    GMarkupParseContext* ctx;
    StringCommandScan scan;
    GError* error = NULL;

    if (!g_str_has_suffix (names[i], ".ui"))
      continue;

    path = g_strconcat ("/com/github/mednaffe/", names[i], NULL);
    bytes = g_resources_lookup_data (path, G_RESOURCE_LOOKUP_FLAGS_NONE, NULL);
    g_free (path);

    if (bytes == NULL)
      continue;

    data = g_bytes_get_data (bytes, &size);
    scan.self = self;
    scan.in_string_object = FALSE;
    scan.capture_command = FALSE;
    scan.command = g_string_new (NULL);
    ctx = g_markup_parse_context_new (&parser, 0, &scan, NULL);

    if (!g_markup_parse_context_parse (ctx, data, size, &error))
    {
      if (error != NULL)
        g_error_free (error);
    }
    else if (!g_markup_parse_context_end_parse (ctx, &error))
    {
      if (error != NULL)
        g_error_free (error);
    }

    g_markup_parse_context_free (ctx);
    g_string_free (scan.command, TRUE);
    g_bytes_unref (bytes);
  }

  g_strfreev (names);
}


InputProfiles*
input_profiles_new (GHashTable* table)
{
  InputProfiles* self = g_new0 (InputProfiles, 1);

  self->table = table;
  self->states = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, port_state_free);
  self->bindings = g_ptr_array_new ();
  self->widget_to_binding = g_hash_table_new (g_direct_hash, g_direct_equal);
  self->command_is_string = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  self->base_snapshot = NULL;
  self->suspended = FALSE;
  self->updating = FALSE;

  input_profiles_scan_string_commands (self);

  return self;
}


void
input_profiles_free (InputProfiles* self)
{
  guint i;

  if (self == NULL)
    return;

  /* The widgets are already gone at this point, so do not touch them. */
  for (i = 0; i < self->bindings->len; i++)
    port_binding_free (g_ptr_array_index (self->bindings, i), FALSE);

  g_ptr_array_free (self->bindings, TRUE);
  g_hash_table_destroy (self->widget_to_binding);
  g_hash_table_destroy (self->command_is_string);
  g_hash_table_destroy (self->states);

  if (self->base_snapshot != NULL)
    g_hash_table_destroy (self->base_snapshot);

  g_free (self);
}


static void
input_profiles_apply_widget (InputProfiles* self,
                             PortState* st,
                             MedWidget* widget,
                             const gchar* command)
{
  gint profile = st->selected;
  const gchar* base = g_hash_table_lookup (self->table, command);
  const gchar* value = g_hash_table_lookup (st->overrides[profile], command);

  if (value == NULL)
    value = base;

  if (value == NULL)
  {
    /* No base value and no override: clear the widget and keep it disabled. */
    med_widget_set_updated (widget, TRUE);
    med_widget_set_value (widget, "");
    med_widget_set_modified (widget, FALSE);
    gtk_widget_set_sensitive ((GtkWidget*) widget, FALSE);
    return;
  }

  med_widget_set_updated (widget, TRUE);
  med_widget_set_value (widget, value);
  med_widget_set_modified (widget, FALSE);
  med_widget_set_updated (widget, FALSE);
  gtk_widget_set_sensitive ((GtkWidget*) widget, TRUE);
}


static void
input_profiles_apply_port (InputProfiles* self,
                           PortBinding* b)
{
  guint i;

  for (i = 0; i < b->widgets->len; i++)
  {
    PortWidget* pw = g_ptr_array_index (b->widgets, i);

    input_profiles_apply_widget (self, b->state, pw->widget, pw->command);
  }
}


static void
input_profiles_widget_realized (GtkWidget* widget,
                                gpointer user_data)
{
  InputProfiles* self = user_data;
  PortBinding* b;
  const gchar* command;

  if ((self == NULL) || (widget == NULL))
    return;

  b = g_hash_table_lookup (self->widget_to_binding, widget);

  if (b == NULL)
    return;

  command = med_widget_get_command ((MedWidget*) widget);

  if (command == NULL)
    return;

  input_profiles_apply_widget (self, b->state, (MedWidget*) widget, command);
}


static void
input_profiles_combo_changed (GtkComboBox* combo,
                              gpointer user_data)
{
  PortBinding* b = user_data;
  InputProfiles* self;
  gint index;

  if ((b == NULL) || (b->self == NULL))
    return;

  self = b->self;

  if (self->updating)
    return;

  index = gtk_combo_box_get_active (combo);

  if ((index < 0) || (index >= N_PROFILES))
    return;

  if (index == b->state->selected)
    return;

  b->state->selected = index;

  input_profiles_apply_port (self, b);
}


gboolean
input_profiles_widget_modified (MedWidget* widget,
                                const gchar* command,
                                const gchar* value,
                                gpointer user_data)
{
  InputProfiles* self = user_data;
  PortBinding* b;
  PortState* st;
  gint profile;
  const gchar* base;
  gboolean is_string;

  if ((self == NULL) || (widget == NULL) || (command == NULL))
    return FALSE;

  b = g_hash_table_lookup (self->widget_to_binding, widget);

  if (b == NULL)
    return FALSE;

  /* Programmatic refresh: swallow the change and leave both the table
     and the profile untouched. */
  if (self->suspended)
    return TRUE;

  st = b->state;
  profile = st->selected;
  base = g_hash_table_lookup (self->table, command);
  is_string = g_hash_table_contains (self->command_is_string, command);

  if ((value != NULL) && ((value[0] != '\0') || is_string) &&
      (g_strcmp0 (value, base) != 0))
    g_hash_table_insert (st->overrides[profile], g_strdup (command), g_strdup (value));
  else
    g_hash_table_remove (st->overrides[profile], command);

  return TRUE;
}


static void
input_profiles_collect_widgets (GtkWidget* widget,
                                GPtrArray* list)
{
  GList* children;
  GList* it;

  if (!GTK_IS_CONTAINER (widget))
    return;

  children = gtk_container_get_children ((GtkContainer*) widget);

  for (it = children; it != NULL; it = it->next)
  {
    GtkWidget* child = it->data;

    if (IS_MED_WIDGET (child))
      g_ptr_array_add (list, child);
    else if (GTK_IS_CONTAINER (child))
      input_profiles_collect_widgets (child, list);
  }

  g_list_free (children);
}


static gboolean
input_profiles_page_is_global (GtkWidget* page)
{
  GtkWidget* stack = gtk_widget_get_parent (page);
  gchar* name = NULL;
  gchar* title = NULL;
  gboolean global = FALSE;

  if ((stack == NULL) || !GTK_IS_STACK (stack))
    return FALSE;

  gtk_container_child_get (GTK_CONTAINER (stack), page, "name", &name, "title", &title, NULL);

  if ((name != NULL) && g_str_has_prefix (name, "global"))
    global = TRUE;

  if ((title != NULL) && (g_ascii_strcasecmp (title, "global") == 0))
    global = TRUE;

  g_free (name);
  g_free (title);

  return global;
}


static GtkWidget*
input_profiles_find_stack_page (GtkWidget* widget)
{
  GtkWidget* p = widget;

  while (p != NULL)
  {
    GtkWidget* parent = gtk_widget_get_parent (p);

    if ((parent != NULL) && GTK_IS_STACK (parent))
      return p;

    p = parent;
  }

  return NULL;
}


static gchar*
input_profiles_derive_port_id (const gchar* sys_prefix,
                               GPtrArray* widgets)
{
  gsize prefix_len = strlen (sys_prefix);
  gchar* found = NULL;
  guint i;

  for (i = 0; i < widgets->len; i++)
  {
    const gchar* command = med_widget_get_command ((MedWidget*) g_ptr_array_index (widgets, i));
    const gchar* rest;
    const gchar* q;
    const gchar* r;

    if ((command == NULL) || !g_str_has_prefix (command, sys_prefix))
      continue;

    rest = command + prefix_len;

    if (!g_str_has_prefix (rest, "port"))
      continue;

    q = rest + 4;

    if (!g_ascii_isdigit (*q))
      continue;

    r = q;
    while (g_ascii_isdigit (*r))
      r++;

    if (*r != '.')
      continue;

    if (found == NULL)
      found = g_strndup (command, r - command);
  }

  return found;
}


static PortBinding*
input_profiles_create_binding (InputProfiles* self,
                               const gchar* port_id,
                               GtkWidget* page_box,
                               GtkWidget* device_combo,
                               GPtrArray* port_widgets)
{
  PortBinding* b;
  GtkWidget* row;
  GtkWidget* profile_box;
  GtkWidget* label;
  GtkWidget* combo;
  guint i;

  b = g_new0 (PortBinding, 1);
  b->self = self;
  b->state = input_profiles_get_state (self, port_id, TRUE);
  b->widgets = g_ptr_array_new ();

  row = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
  profile_box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);

  label = gtk_label_new ("Profile");
  gtk_label_set_xalign (GTK_LABEL (label), 1.0);
  gtk_label_set_width_chars (GTK_LABEL (label), 8);

  combo = gtk_combo_box_text_new ();
  gtk_combo_box_text_append_text (GTK_COMBO_BOX_TEXT (combo), "Profile 1");
  gtk_combo_box_text_append_text (GTK_COMBO_BOX_TEXT (combo), "Profile 2");
  gtk_combo_box_text_append_text (GTK_COMBO_BOX_TEXT (combo), "Profile 3");
  g_object_set (combo, "width-request", 120, NULL);

  gtk_box_pack_start (GTK_BOX (profile_box), label, FALSE, FALSE, 0);
  gtk_box_pack_start (GTK_BOX (profile_box), combo, FALSE, FALSE, 12);

  b->combo = GTK_COMBO_BOX_TEXT (combo);

  if (device_combo != NULL)
  {
    g_object_ref (device_combo);
    gtk_container_remove (GTK_CONTAINER (page_box), device_combo);
    gtk_box_pack_start (GTK_BOX (row), device_combo, FALSE, TRUE, 0);
    g_object_unref (device_combo);

    gtk_widget_set_margin_start (profile_box, 24);
    gtk_box_pack_start (GTK_BOX (row), profile_box, FALSE, TRUE, 0);
  }
  else
  {
    gtk_box_pack_start (GTK_BOX (row), profile_box, FALSE, TRUE, 0);
  }

  for (i = 0; i < port_widgets->len; i++)
  {
    GtkWidget* widget = g_ptr_array_index (port_widgets, i);
    const gchar* command = med_widget_get_command ((MedWidget*) widget);
    PortWidget* pw;
    gchar* key;
    gboolean is_string;

    if (command == NULL)
      continue;

    is_string = G_TYPE_CHECK_INSTANCE_TYPE (widget, med_input_get_type ()) ||
                G_TYPE_CHECK_INSTANCE_TYPE (widget, med_entry_get_type ());

    if (is_string)
      g_hash_table_add (self->command_is_string, g_strdup (command));

    pw = g_new0 (PortWidget, 1);
    pw->widget = (MedWidget*) widget;
    pw->command = g_strdup (command);
    g_ptr_array_add (b->widgets, pw);

    /* Move legacy overrides from mednaffe.conf [EMU] to Profile 1. */
    key = g_strconcat ("-", command, NULL);

    if (g_hash_table_contains (self->table, key))
    {
      const gchar* legacy = g_hash_table_lookup (self->table, key);
      const gchar* base = g_hash_table_lookup (self->table, command);

      if ((legacy != NULL) && (g_strcmp0 (legacy, base) != 0) &&
          !g_hash_table_contains (b->state->overrides[0], command))
        g_hash_table_insert (b->state->overrides[0], g_strdup (command), g_strdup (legacy));

      g_hash_table_remove (self->table, key);
    }

    g_free (key);

    if (!is_string)
    {
      gint p;

      for (p = 0; p < N_PROFILES; p++)
      {
        const gchar* ov = g_hash_table_lookup (b->state->overrides[p], command);

        if ((ov != NULL) && (ov[0] == '\0'))
          g_hash_table_remove (b->state->overrides[p], command);
      }
    }

    g_hash_table_insert (self->widget_to_binding, widget, b);
    pw->realize_handler = g_signal_connect (widget,
                                            "realize",
                                            G_CALLBACK (input_profiles_widget_realized),
                                            self);
  }

  self->updating = TRUE;
  gtk_combo_box_set_active (GTK_COMBO_BOX (combo), b->state->selected);
  self->updating = FALSE;

  b->combo_handler = g_signal_connect (combo,
                                       "changed",
                                       G_CALLBACK (input_profiles_combo_changed),
                                       b);

  gtk_box_pack_start (GTK_BOX (page_box), row, FALSE, TRUE, 0);
  gtk_box_reorder_child (GTK_BOX (page_box), row, 0);
  gtk_widget_show_all (row);

  g_ptr_array_add (self->bindings, b);

  input_profiles_apply_port (self, b);

  return b;
}


void
input_profiles_attach_ui (InputProfiles* self,
                          GtkWidget* root,
                          const gchar* sys_name)
{
  GPtrArray* all;
  gchar* sys_prefix;
  GHashTable* assigned;
  GPtrArray* groups;
  GHashTable* page_map;
  guint i;

  if ((self == NULL) || (root == NULL) || (sys_name == NULL))
    return;

  input_profiles_detach_ui (self);

  all = g_ptr_array_new ();
  input_profiles_collect_widgets (root, all);

  sys_prefix = g_strdup_printf ("%s.input.", sys_name);
  assigned = g_hash_table_new (g_direct_hash, g_direct_equal);

  /* Ports that have an "Input device" combo box. */
  for (i = 0; i < all->len; i++)
  {
    GtkWidget* widget = g_ptr_array_index (all, i);
    const gchar* command;
    const gchar* label;
    GtkWidget* page_box;
    GPtrArray* port_widgets;
    GPtrArray* filtered;
    guint j;

    if (!G_TYPE_CHECK_INSTANCE_TYPE (widget, med_combo_box_get_type ()))
      continue;

    label = med_combo_box_get_label ((MedComboBox*) widget);

    if (g_strcmp0 (label, "Input device") != 0)
      continue;

    command = med_widget_get_command ((MedWidget*) widget);

    if ((command == NULL) || !g_str_has_prefix (command, sys_prefix))
      continue;

    page_box = gtk_widget_get_parent (widget);

    if ((page_box == NULL) || !GTK_IS_BOX (page_box))
      continue;

    port_widgets = g_ptr_array_new ();
    input_profiles_collect_widgets (page_box, port_widgets);

    filtered = g_ptr_array_new ();

    for (j = 0; j < port_widgets->len; j++)
    {
      GtkWidget* w = g_ptr_array_index (port_widgets, j);
      const gchar* wcommand = med_widget_get_command ((MedWidget*) w);

      if ((wcommand == NULL) || !g_str_has_prefix (wcommand, sys_prefix))
        continue;

      if (g_hash_table_contains (assigned, w))
        continue;

      g_ptr_array_add (filtered, w);
      g_hash_table_add (assigned, w);
    }

    g_ptr_array_free (port_widgets, TRUE);

    if (filtered->len > 0)
      input_profiles_create_binding (self, command, page_box, widget, filtered);

    g_ptr_array_free (filtered, TRUE);
  }

  /* Pages without an "Input device" combo box (stack pages). */
  groups = g_ptr_array_new_with_free_func (page_group_free);
  page_map = g_hash_table_new (g_direct_hash, g_direct_equal);

  for (i = 0; i < all->len; i++)
  {
    GtkWidget* widget = g_ptr_array_index (all, i);
    const gchar* command = med_widget_get_command ((MedWidget*) widget);
    GtkWidget* page;
    PageGroup* group;

    if ((command == NULL) || !g_str_has_prefix (command, sys_prefix))
      continue;

    if (g_hash_table_contains (assigned, widget))
      continue;

    page = input_profiles_find_stack_page (widget);

    if ((page == NULL) || input_profiles_page_is_global (page))
      continue;

    group = g_hash_table_lookup (page_map, page);

    if (group == NULL)
    {
      group = g_new0 (PageGroup, 1);
      group->page = page;
      group->widgets = g_ptr_array_new ();
      g_hash_table_insert (page_map, page, group);
      g_ptr_array_add (groups, group);
    }

    g_ptr_array_add (group->widgets, widget);
  }

  {
    gint page_index = 0;
    guint g;

    for (g = 0; g < groups->len; g++)
    {
      PageGroup* group = g_ptr_array_index (groups, g);
      gchar* port_id;

      if (!GTK_IS_BOX (group->page) || (group->widgets->len == 0))
        continue;

      page_index++;

      port_id = input_profiles_derive_port_id (sys_prefix, group->widgets);

      if (port_id == NULL)
        port_id = g_strdup_printf ("%sport%d", sys_prefix, page_index);

      input_profiles_create_binding (self, port_id, group->page, NULL, group->widgets);

      g_free (port_id);
    }
  }

  g_hash_table_destroy (page_map);
  g_ptr_array_free (groups, TRUE);
  g_hash_table_destroy (assigned);
  g_ptr_array_free (all, TRUE);
  g_free (sys_prefix);
}


void
input_profiles_detach_ui (InputProfiles* self)
{
  guint i;

  if (self == NULL)
    return;

  for (i = 0; i < self->bindings->len; i++)
    port_binding_free (g_ptr_array_index (self->bindings, i), TRUE);

  g_ptr_array_set_size (self->bindings, 0);
  g_hash_table_remove_all (self->widget_to_binding);
}


void
input_profiles_refresh_ui (InputProfiles* self)
{
  guint i;

  if (self == NULL)
    return;

  for (i = 0; i < self->bindings->len; i++)
    input_profiles_apply_port (self, g_ptr_array_index (self->bindings, i));
}


void
input_profiles_set_sensitive (InputProfiles* self,
                              gboolean sensitive)
{
  guint i;

  if (self == NULL)
    return;

  for (i = 0; i < self->bindings->len; i++)
  {
    PortBinding* b = g_ptr_array_index (self->bindings, i);

    if (b->combo != NULL)
      gtk_widget_set_sensitive ((GtkWidget*) b->combo, sensitive);
  }
}


void
input_profiles_set_suspended (InputProfiles* self,
                              gboolean suspended)
{
  if (self == NULL)
    return;

  self->suspended = suspended;
}


/* Mednafen writes command-line settings back to mednafen.cfg when it exits.
   Save the base values of all profile commands before the reload so each
   profile can keep its own values relative to the new base. */
void
input_profiles_snapshot_base (InputProfiles* self)
{
  GHashTableIter iter;
  gpointer k, v;

  if (self == NULL)
    return;

  if (self->base_snapshot != NULL)
    g_hash_table_destroy (self->base_snapshot);

  self->base_snapshot = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_free);

  g_hash_table_iter_init (&iter, self->states);

  while (g_hash_table_iter_next (&iter, &k, &v))
  {
    PortState* st = v;
    gint p;

    for (p = 0; p < N_PROFILES; p++)
    {
      GHashTableIter oit;
      gpointer ok, ov;

      g_hash_table_iter_init (&oit, st->overrides[p]);

      while (g_hash_table_iter_next (&oit, &ok, &ov))
      {
        const gchar* command = ok;
        const gchar* value;

        if (g_hash_table_contains (self->base_snapshot, command))
          continue;

        value = g_hash_table_lookup (self->table, command);

        if (value != NULL)
          g_hash_table_insert (self->base_snapshot, g_strdup (command), g_strdup (value));
      }
    }
  }
}


void
input_profiles_rebase (InputProfiles* self)
{
  GHashTableIter iter;
  gpointer k, v;

  if ((self == NULL) || (self->base_snapshot == NULL))
    return;

  g_hash_table_iter_init (&iter, self->states);

  while (g_hash_table_iter_next (&iter, &k, &v))
  {
    PortState* st = v;
    GHashTable* commands = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
    GHashTableIter cit;
    gpointer ck, cv;
    gint p;

    for (p = 0; p < N_PROFILES; p++)
    {
      GHashTableIter oit;
      gpointer ok, ov;

      g_hash_table_iter_init (&oit, st->overrides[p]);

      while (g_hash_table_iter_next (&oit, &ok, &ov))
        g_hash_table_add (commands, g_strdup (ok));
    }

    g_hash_table_iter_init (&cit, commands);

    while (g_hash_table_iter_next (&cit, &ck, &cv))
    {
      const gchar* command = ck;
      const gchar* old_base = g_hash_table_lookup (self->base_snapshot, command);
      const gchar* new_base = g_hash_table_lookup (self->table, command);
      gboolean is_string;
      gint q;

      if (g_strcmp0 (old_base, new_base) == 0)
        continue;

      is_string = g_hash_table_contains (self->command_is_string, command);

      for (q = 0; q < N_PROFILES; q++)
      {
        const gchar* ov = g_hash_table_lookup (st->overrides[q], command);
        const gchar* resolved = (ov != NULL) ? ov : old_base;

        if ((resolved != NULL) && (resolved[0] == '\0') && !is_string)
          resolved = NULL;

        if (resolved == NULL)
        {
          /* Keep an explicit empty value for string settings so a profile
             that had no value does not adopt the value Mednafen just wrote
             to the config. Non-string settings reject an empty value. */
          if ((new_base != NULL) && is_string)
            g_hash_table_insert (st->overrides[q], g_strdup (command), g_strdup (""));
          else
            g_hash_table_remove (st->overrides[q], command);
        }
        else if (g_strcmp0 (resolved, new_base) == 0)
          g_hash_table_remove (st->overrides[q], command);
        else
        {
          gchar* value = g_strdup (resolved);
          g_hash_table_insert (st->overrides[q], g_strdup (command), value);
        }
      }
    }

    g_hash_table_destroy (commands);
  }

  g_hash_table_destroy (self->base_snapshot);
  self->base_snapshot = NULL;
}


void
input_profiles_load (InputProfiles* self,
                     GKeyFile* key)
{
  gchar** groups;
  guint i;

  if ((self == NULL) || (key == NULL))
    return;

  groups = g_key_file_get_groups (key, NULL);

  if (groups == NULL)
    return;

  for (i = 0; groups[i] != NULL; i++)
  {
    const gchar* group = groups[i];

    if (g_strcmp0 (group, PROFILES_GROUP) == 0)
    {
      gchar** keys = g_key_file_get_keys (key, group, NULL, NULL);
      guint j;

      if (keys == NULL)
        continue;

      for (j = 0; keys[j] != NULL; j++)
      {
        gint n = g_key_file_get_integer (key, group, keys[j], NULL);

        if ((n >= 1) && (n <= N_PROFILES))
        {
          PortState* st = input_profiles_get_state (self, keys[j], TRUE);
          st->selected = n - 1;
        }
      }

      g_strfreev (keys);
    }
    else if (g_str_has_prefix (group, PROFILE_GROUP_PREFIX))
    {
      const gchar* rest = group + strlen (PROFILE_GROUP_PREFIX);
      const gchar* last = strrchr (rest, ' ');
      gchar* port_id;
      gint n;

      if (last == NULL)
        continue;

      port_id = g_strndup (rest, last - rest);
      n = atoi (last + 1);

      if ((n >= 1) && (n <= N_PROFILES) && (port_id[0] != '\0'))
      {
        PortState* st = input_profiles_get_state (self, port_id, TRUE);
        gint profile = n - 1;
        gchar** keys = g_key_file_get_keys (key, group, NULL, NULL);
        guint j;

        g_hash_table_remove_all (st->overrides[profile]);

        if (keys != NULL)
        {
          for (j = 0; keys[j] != NULL; j++)
          {
            gchar* value = g_key_file_get_string (key, group, keys[j], NULL);

            if (value != NULL)
            {
              gchar* table_key = g_strconcat ("-", keys[j], NULL);

              if ((value[0] != '\0') ||
                  g_hash_table_contains (self->command_is_string, keys[j]))
                g_hash_table_insert (st->overrides[profile], g_strdup (keys[j]), value);
              else
                g_free (value);

              g_hash_table_remove (self->table, table_key);
              g_free (table_key);
            }
          }

          g_strfreev (keys);
        }
      }

      g_free (port_id);
    }
  }

  g_strfreev (groups);
}


void
input_profiles_save (InputProfiles* self,
                     GKeyFile* key)
{
  GHashTableIter iter;
  gpointer k, v;

  if ((self == NULL) || (key == NULL))
    return;

  g_hash_table_iter_init (&iter, self->states);

  while (g_hash_table_iter_next (&iter, &k, &v))
  {
    PortState* st = v;
    gint p;

    if (st->selected != 0)
      g_key_file_set_integer (key, PROFILES_GROUP, st->port_id, st->selected + 1);

    for (p = 0; p < N_PROFILES; p++)
    {
      GHashTableIter it2;
      gpointer k2, v2;
      gchar* group = NULL;

      g_hash_table_iter_init (&it2, st->overrides[p]);

      while (g_hash_table_iter_next (&it2, &k2, &v2))
      {
        const gchar* base = g_hash_table_lookup (self->table, k2);

        if (g_strcmp0 ((const gchar*) v2, base) == 0)
          continue;

        if ((((const gchar*) v2)[0] == '\0') &&
            !g_hash_table_contains (self->command_is_string, k2))
          continue;

        if (group == NULL)
          group = g_strdup_printf ("%s%s %d", PROFILE_GROUP_PREFIX, st->port_id, p + 1);

        g_key_file_set_string (key, group, (const gchar*) k2, (const gchar*) v2);
      }

      g_free (group);
    }
  }
}


gchar**
input_profiles_build_launch_args (InputProfiles* self)
{
  GHashTableIter iter;
  gpointer k, v;
  GPtrArray* args;

  if (self == NULL)
    return NULL;

  args = g_ptr_array_new ();

  g_hash_table_iter_init (&iter, self->states);

  while (g_hash_table_iter_next (&iter, &k, &v))
  {
    PortState* st = v;
    gint profile = st->selected;
    GHashTableIter it2;
    gpointer k2, v2;

    g_hash_table_iter_init (&it2, st->overrides[profile]);

    while (g_hash_table_iter_next (&it2, &k2, &v2))
    {
      const gchar* base = g_hash_table_lookup (self->table, k2);
      gboolean is_string = g_hash_table_contains (self->command_is_string, (const gchar*) k2);

      if (v2 == NULL)
        continue;

      if ((((const gchar*) v2)[0] == '\0') && !is_string)
        continue;

      if (g_strcmp0 ((const gchar*) v2, base) == 0)
        continue;

      g_ptr_array_add (args, g_strconcat ("-", (const gchar*) k2, NULL));
      g_ptr_array_add (args, g_strdup ((const gchar*) v2));
    }
  }

  g_ptr_array_add (args, NULL);

  return (gchar**) g_ptr_array_free (args, FALSE);
}
